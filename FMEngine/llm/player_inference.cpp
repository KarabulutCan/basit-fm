#include "player_inference.hpp"
#include <objbase.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/Windows.Web.Http.Filters.h>
#include <algorithm>
#include <chrono>
#include <sstream>
#include <utility>

namespace fm::llm {
namespace {
using namespace std::chrono_literals;
using namespace winrt;
using namespace Windows::Data::Json;
using namespace Windows::Web::Http;
using Windows::Foundation::AsyncStatus;
// WinRT caches agile HTTP activation factories across successive matches.
struct ProcessMta {
    CO_MTA_USAGE_COOKIE cookie{};
    ProcessMta() { check_hresult(CoIncrementMTAUsage(&cookie)); }
    ~ProcessMta() { clear_factory_cache(); CoDecrementMTAUsage(cookie); }
};
struct Apartment {
    Apartment() { init_apartment(apartment_type::multi_threaded); }
    ~Apartment() { uninit_apartment(); }
};

std::string promptFor(const PlayerObservation& o) {
    constexpr auto events=std::to_array<std::string_view>({"kickoff","pass started","pass received","interception","tackle",
        "shot","save","goal","goal kick","half time","full time","offside","corner","cross into the area"});
    static_assert(events.size()==static_cast<unsigned>(EventKind::cross)+1);
    std::ostringstream s;
    s<<"You are one footballer. Decide YOUR next short-term plan for three situations: you have the ball, your teammate has it, an opponent has it. "
     <<"Use your individual strengths, position, pressure and personal history. Return one allowed option for each. "
     <<"Your team: "<<(o.player<teamSize?"home":"away")<<", shirt "<<(o.player%teamSize+1)<<", role "<<roleKey(o.role)
     <<". Match second "<<o.tick/ticksPerSecond<<", home-away goals "<<o.score.goals[0]<<'-'<<o.score.goals[1]
     <<". You are at ("<<int(o.position.x)<<','<<int(o.position.y)<<"), ball at ("<<int(o.ball.x)<<','<<int(o.ball.y)
     <<"). "<<(o.ballHeld?"Ball held by ":"Ball in flight, last played by ")<<(o.possessionPlayer==o.player?"you":o.possessionPlayer/teamSize==o.player/teamSize?"teammate":"opponent")
     <<". Your facing vector ("<<o.facing.x<<','<<o.facing.y<<"), your closest boot to ball "<<o.bootDistance<<" m"
     <<". Closest opponent is at ("<<o.nearestOpponent.x<<','<<o.nearestOpponent.y<<")"
     <<". Ball nearly stationary under control for "<<static_cast<float>(o.stationaryTicks)/ticksPerSecond<<" seconds"
     <<". "<<(o.ballExposed?"The ball is exposed. Judge your own opportunity to step in.":"Assess cover and support from your position.")
     <<". Nearest opponent "<<int(o.opponentDistance)<<" m, opposing goal "<<int(o.goalDistance)<<" m. Energy now "
     <<o.energy<<" out of a starting "<<o.profile.initialEnergy()<<". Your ratings /100: ";
    for(unsigned i=0;i<attributeCount;++i) s<<attributeNames[i].key<<'='<<o.profile[static_cast<Attribute>(i)]<<' ';
    s<<". Current individual plan: "<<onBallKeys.at(static_cast<unsigned>(o.current.onBall))<<", "
     <<supportKeys.at(static_cast<unsigned>(o.current.support))<<", "<<defendingKeys.at(static_cast<unsigned>(o.current.defending))
     <<". Your recent involvement (match seconds): ";
    for(unsigned i=0;i<o.recentCount;++i) {
        const auto& e=o.recent[i];
        s<<e.tick/ticksPerSecond<<' '<<events.at(static_cast<unsigned>(e.kind))
         <<(e.player==o.player?" (actor); ":" (other player); ");
    }
    return s.str();
}
template<class Names>
JsonObject options(const Names& names) {
    JsonArray values;
    for(const auto name:names) values.Append(JsonValue::CreateStringValue(to_hstring(name)));
    JsonObject result;
    result.SetNamedValue(L"type",JsonValue::CreateStringValue(L"string"));
    result.SetNamedValue(L"enum",values);
    return result;
}
JsonObject makeRequest(const PlayerObservation& o) {
    JsonObject schema=JsonObject::Parse(LR"({"type":"object","required":["onBall","support","defending"],"additionalProperties":false})");
    JsonObject properties;
    if(o.role==Role::goalkeeper) {
        properties.SetNamedValue(L"onBall",options(std::array{onBallKeys[0]}));
        properties.SetNamedValue(L"support",options(std::array{supportKeys[0],supportKeys[1]}));
        properties.SetNamedValue(L"defending",options(std::array{defendingKeys[0],defendingKeys[2]}));
    } else {
        properties.SetNamedValue(L"onBall",options(onBallKeys));
        properties.SetNamedValue(L"support",options(supportKeys));
        properties.SetNamedValue(L"defending",options(defendingKeys));
    }
    schema.SetNamedValue(L"properties",properties);
    JsonObject body=JsonObject::Parse(LR"({"model":"qwen3.5:0.8b","stream":false,"think":false,"options":{"temperature":0.45,"num_ctx":4096,"num_predict":64}})");
    body.GetNamedObject(L"options").SetNamedValue(L"seed",JsonValue::CreateNumberValue(o.id));
    body.SetNamedValue(L"format",schema);
    JsonObject message;
    message.SetNamedValue(L"role",JsonValue::CreateStringValue(L"user"));
    message.SetNamedValue(L"content",JsonValue::CreateStringValue(to_hstring(promptFor(o))));
    JsonArray messages; messages.Append(message);
    body.SetNamedValue(L"messages",messages);
    return body;
}
template<class Operation>
auto awaitResponse(const Operation& operation,std::stop_token stop,std::chrono::steady_clock::time_point deadline) {
    while(operation.Status()==AsyncStatus::Started) {
        if(stop.stop_requested() || std::chrono::steady_clock::now()>=deadline) {
            operation.Cancel();
            throw std::runtime_error("Player inference cancelled or timed out");
        }
        std::this_thread::sleep_for(20ms);
    }
    return operation.GetResults();
}
template<class Enum,class Names>
Enum choice(const JsonObject& answer,const wchar_t* key,const Names& names) {
    const auto value=to_string(answer.GetNamedString(key));
    const auto it=std::find(names.begin(),names.end(),value);
    if(it==names.end()) throw std::invalid_argument("Unknown player intent");
    return static_cast<Enum>(it-names.begin());
}
PlanProposal infer(const HttpClient& client,const PlayerObservation& o,std::stop_token stop) {
    const auto deadline=std::chrono::steady_clock::now()+150s;
    HttpStringContent body(makeRequest(o).Stringify(),Windows::Storage::Streams::UnicodeEncoding::Utf8,L"application/json");
    auto response=awaitResponse(client.PostAsync(Windows::Foundation::Uri(L"http://127.0.0.1:11434/api/chat"),body),stop,deadline);
    if(!response.IsSuccessStatusCode()) throw std::runtime_error("Local model unavailable");
    auto reply=JsonObject::Parse(awaitResponse(response.Content().ReadAsStringAsync(),stop,deadline));
    if(!reply.GetNamedBoolean(L"done") || reply.GetNamedString(L"done_reason",L"")==L"length")
        throw std::invalid_argument("Incomplete model response");
    auto answer=JsonObject::Parse(reply.GetNamedObject(L"message").GetNamedString(L"content"));
    if(answer.Size()!=3) throw std::invalid_argument("Invalid player plan fields");
    PlayerPlan p{choice<OnBall>(answer,L"onBall",onBallKeys),choice<Support>(answer,L"support",supportKeys),
                 choice<Defending>(answer,L"defending",defendingKeys)};
    if(!validPlan(o.role,p)) throw std::invalid_argument("Plan incompatible with role");
    return {o.player,o.tick,o.restart,p,o.id};
}
}
PlayerInference::PlayerInference(Predict predict):predict_(std::move(predict)) {
    // Keep requests on our side of the HTTP boundary so a newly exposed ball can take priority.
    for(int i=0;i<2;++i) workers_.emplace_back([this](std::stop_token stop){run(stop);});
}
PlayerInference::~PlayerInference() {
    for(auto& worker:workers_) worker.request_stop();
}
void PlayerInference::submit(PlayerObservation observation) {
    {
        std::lock_guard lock(mutex_);
        auto& inbox=players_.at(observation.player);
        if(observation.restart<restart_) return;
        restart_=observation.restart;
        newestTick_=std::max(newestTick_,observation.tick);
        if(inbox.pending && inbox.pending->tick>observation.tick) return;
        if(!inbox.pending || inbox.pending->restart!=restart_) inbox.queuedAt=++sequence_;
        inbox.pending=std::move(observation);
    }
    wake_.notify_one();
}
void PlayerInference::submit(const std::array<PlayerObservation,2*teamSize>& observations) {
    for(const auto& observation:observations) submit(observation);
}
std::vector<PlanProposal> PlayerInference::take() {
    std::lock_guard lock(mutex_);
    std::vector<PlanProposal> result;
    for(auto& inbox:players_) {
        if(inbox.completed) { result.push_back(*inbox.completed); inbox.completed.reset(); }
    }
    return result;
}
int PlayerInference::nextPlayer() const {
    int selected=-1, bestPriority=-1;
    // Every third dispatch serves the longest-waiting player, including players off the ball.
    const bool oldestFirst=dispatched_%3==2;
    for(int i=0;i<2*teamSize;++i) {
        const auto& inbox=players_[i];
        if(inbox.active || !inbox.pending) continue;
        const auto& o=*inbox.pending;
        if(o.restart!=restart_ || newestTick_-o.tick>planLifetime) continue;
        int priority=0;
        if(!oldestFirst) {
            if(o.ballHeld && o.possessionPlayer==i) priority=2;
            else if(o.bootDistance<7.f) priority=1;
        }
        if(priority>bestPriority || (priority==bestPriority && inbox.queuedAt<players_[selected].queuedAt)) {
            selected=i;
            bestPriority=priority;
        }
    }
    return selected;
}
void PlayerInference::run(std::stop_token stop) {
    try {
        std::optional<Apartment> apartment;
        HttpClient client{nullptr};
        if(!predict_) {
            static const ProcessMta processMta;
            apartment.emplace();
            Filters::HttpBaseProtocolFilter filter;
            filter.UseProxy(false);
            filter.AllowAutoRedirect(false);
            client=HttpClient(filter);
        }
        while(!stop.stop_requested()) {
            int slot=-1;
            std::optional<PlayerObservation> observation;
            {
                std::unique_lock lock(mutex_);
                if(!wake_.wait(lock,stop,[&]{slot=nextPlayer();return slot>=0;}) || stop.stop_requested()) break;
                auto& inbox=players_[slot];
                observation=std::exchange(inbox.pending,std::nullopt);
                inbox.active=true;
                ++dispatched_;
            }
            std::optional<PlanProposal> result;
            try {
                result=predict_?predict_(*observation,stop):infer(client,*observation,stop);
            } catch(...) { /* The individual profile stays active until a valid reply arrives. */ }
            {
                std::unique_lock lock(mutex_);
                auto& inbox=players_[slot];
                inbox.active=false;
                if(result) inbox.completed=*result;
                else wake_.wait_for(lock,stop,3s,[]{return false;});
            }
            wake_.notify_all();
        }
    } catch(...) { /* Windows HTTP initialization failed. Individual profile plans remain active. */ }
}
}
