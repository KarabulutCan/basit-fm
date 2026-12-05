#include <assets.hpp>
#include <camera.hpp>
#include <binary.hpp>
#include <input.hpp>
#include <input/gamepad.hpp>
#include <messages.hpp>
#include <physics.hpp>
#include <runtime.hpp>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace std::chrono_literals;
namespace {
void check(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
void lifecycle() {
    fm::engine::Runtime run;
    struct Counter { int value=0; };
    auto entity=run.world().create(); run.world().emplace<Counter>(entity);
    std::vector<int> order;
    run.addSystem([&](auto& world,auto tick) {
        ++world.template get<Counter>(entity).value;
        order.push_back(1);
        if(tick==3) run.pause();
    });
    run.addSystem([&](auto&,auto){order.push_back(2);});
    check(run.update(5ms)==0 && run.update(12ms)==1,"Fractional clock drift");
    check(run.update(500ms)==2 && run.tick()==3 && run.advance(100)==0,"Pause boundary lost");
    check(order==std::vector<int>({1,2,1,2,1,2}),"System order changed");
    run.resume();
    check(run.update(16ms)==0 && run.update(1ms)==1,"Paused time leaked");
    check(run.world().get<Counter>(entity).value==4 && run.diagnostics().batches==3,"ECS or telemetry mismatch");
    run.stop(); run.resume(); check(run.update(1s)==0,"Stopped engine resumed");
    fm::engine::Runtime broken;
    broken.addSystem([&](auto&,auto){broken.advance(1);});
    try { broken.advance(1); } catch(const std::logic_error&) {}
    check(broken.status()==fm::engine::RunState::stopped,"Recursive dispatch not contained");
}
void resourcesAndInput() {
    fm::assets::Cache<int> cache;
    auto first=cache.load("a",[]{return 17;});
    auto same=cache.load("a",[]{return 99;});
    check(first==same && cache.unload("a") && *first==17,"Resource lifetime broken");
    try { cache.load("b",[]()->int{throw std::runtime_error("load");}); } catch(const std::runtime_error&) {}
    check(cache.size()==0 && *cache.load("b",[]{return 3;})==3,"Failed load poisoned cache");
    fm::engine::Input input;
    input.key('H',true); input.key('H',true);
    check(input.held('H') && input.pressed('H'),"Missing press");
    input.beginFrame(); input.key('H',true);
    check(!input.pressed('H') && input.held('H'),"Repeat became new press");
    input.releaseAll(); check(input.released('H') && !input.held('H'),"Focus release failed");
    fm::engine::Gamepad pad;
    pad.update(fm::engine::PadSample{1,100,100,32767,0,20,255});
    check(pad.connected() && pad.pressed(1) && pad.leftStick==fm::Point{} &&
          pad.rightStick.x==1 && pad.leftTrigger==0 && pad.rightTrigger==1,"Gamepad axes or edge failed");
    pad.update(std::nullopt);
    check(pad.released(1) && !pad.connected(),"Disconnected input retained button");
    fm::engine::Journal<int> log; log.publish(17);
    fm::engine::CommandQueue<int> commands; commands.push(1); commands.push(2);
    check(commands.take()==std::vector<int>({1,2}) && commands.take().empty() && log.records()[0]==17,"Messaging failed");
    fm::binary::Writer writer; writer.u32(0x10203040); writer.f32(1.25f);
    const auto bytes=std::move(writer).finish(); fm::binary::Reader r(bytes);
    check(bytes.front()==0x10 && r.u32()==0x10203040 && r.f32()==1.25f && r.done(),"Wire order mismatch");
    bool truncated=false; try { r.u32(); } catch(const std::invalid_argument&) { truncated=true; }
    check(truncated,"Truncation not detected");
}
void physics() {
    fm::Camera2D camera{{10,20},80,60};
    const auto roundtrip=camera.toWorld(camera.toScreen({13,25},1000,600),1000,600);
    check(std::hypot(roundtrip.x-13,roundtrip.y-25)<.0001f && camera.fit(1000,600).x==100,
          "Camera letterboxing mismatch");
    entt::registry world;
    const auto a=world.create(), b=world.create();
    using fm::physics::Body2D;
    world.emplace<Body2D>(a,Body2D{{{0,0},1},{1,0},1});
    world.emplace<Body2D>(b,Body2D{{{1.8f,0},1},{},0});
    fm::physics::step(world,.1f,1);
    const auto& moving=world.get<Body2D>(a);
    check(std::abs(moving.shape.centre.x+.2f)<.001f && moving.velocity.x<0 &&
          world.get<Body2D>(b).shape.centre.x==1.8f,"Circle impulse or immovable body failed");
    check(fm::physics::segmentDistanceSquared({0,0},{10,0},{5,2})==4 &&
          fm::physics::segmentDistanceSquared({0,0},{0,0},{1,0})==1,"Sweep distance failed");
}
}
int main() {
    try { lifecycle(); resourcesAndInput(); physics(); std::cout<<"Standalone engine systems OK\n"; }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
