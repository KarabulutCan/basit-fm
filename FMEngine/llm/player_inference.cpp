#include "player_inference.hpp"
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
    body.GetNamedObject(L"options").SetNamedValue(L"seed",JsonValue::CreateNumberValue(o.player+1));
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
    return {o.player,o.tick,o.restart,p};
}
}
PlayerInference::PlayerInference(Predict predict):predict_(std::move(predict)) {
    for(std::size_t i=0;i<players_.size();++i)
        workers_.emplace_back([this,i](std::stop_token stop){run(players_[i],stop);});
}
PlayerInference::~PlayerInference() {
    for(auto& worker:workers_) worker.request_stop();
}
void PlayerInference::submit(PlayerObservation observation) {
    auto& inbox=players_.at(observation.player);
    {
        std::lock_guard lock(inbox.mutex);
        inbox.pending=std::move(observation);
    }
    inbox.wake.notify_one();
}
void PlayerInference::submit(const std::array<PlayerObservation,2*teamSize>& observations) {
    for(const auto& observation:observations) submit(observation);
}
std::vector<PlanProposal> PlayerInference::take() {
    std::vector<PlanProposal> result;
    for(auto& inbox:players_) {
        std::lock_guard lock(inbox.mutex);
        if(inbox.completed) { result.push_back(*inbox.completed); inbox.completed.reset(); }
    }
    return result;
}
void PlayerInference::run(PlayerInbox& inbox,std::stop_token stop) {
    try {
        Apartment apartment;
        Filters::HttpBaseProtocolFilter filter;
        filter.UseProxy(false);
        filter.AllowAutoRedirect(false);
        HttpClient client(filter);
        while(!stop.stop_requested()) {
            std::optional<PlayerObservation> next;
            {
                std::unique_lock lock(inbox.mutex);
                if(!inbox.wake.wait(lock,stop,[&inbox]{return inbox.pending.has_value();})) break;
                next=std::exchange(inbox.pending,std::nullopt);
            }
            try {
                auto result=predict_?predict_(*next,stop):infer(client,*next,stop);
                std::lock_guard lock(inbox.mutex);
                inbox.completed=result;
            } catch(...) {
                std::unique_lock lock(inbox.mutex);
                inbox.wake.wait_for(lock,stop,3s,[]{return false;});
            }
        }
    } catch(...) { /* Windows HTTP initialization failed. Individual profile plans remain active. */ }
}
}
