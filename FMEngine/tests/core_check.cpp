#include <match.hpp>
#include <footwork.hpp>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
}

int main() {
    try {
        fm::Match live, fast;
        check(!live.startSecondHalf(), "Unexpected second kickoff");
        check(!live.passTo(-1) && !live.passTo(22) && !live.passTo(9) && !live.passTo(11),
              "Invalid pass accepted");
        check(live.passTo(6) && fast.passTo(6), "Kickoff pass rejected");
        check(!live.passTo(7), "Second pass accepted while ball is in flight");
        const auto start=live.state().ball;
        const auto initial=live.state().facing->at(9);
        constexpr float surfaceGap=fm::footwork::bodyRadius+fm::footwork::ballRadius-.001f;
        check(initial.x==1 && fm::footwork::distance(start,live.state().players[9])>=surfaceGap,"Kickoff ball sits on carrier");
        unsigned delay=0;
        while(std::holds_alternative<fm::Possession>(live.state().control) && delay<240) {
            const auto prior=live.state().facing->at(9);
            live.advance(); ++delay;
            const auto now=live.state().facing->at(9);
            check(prior.x*now.x+prior.y*now.y>.98f,"Facing snapped during a reverse pass");
            if(std::holds_alternative<fm::Possession>(live.state().control))
                check(fm::footwork::distance(live.state().ball,live.state().players[9])>=surfaceGap && live.state().ball==start &&
                      fm::footwork::bootDistance(live.state().players[9],now,start)<=fm::footwork::toeRadius+fm::footwork::ballRadius,
                      "Planted turn dragged the ball or lost boot contact");
        }
        check(delay>10 && delay<fm::ticksPerSecond,"Reverse pass stalled or launched without turning");
        const auto line=fm::footwork::towards(start,live.state().players[6],initial);
        const auto facing=live.state().facing->at(9);
        check(facing.x*line.x+facing.y*line.y>=.978f &&
              fm::footwork::bootDistance(live.state().players[9],facing,start)<=fm::footwork::footReach,"Pass missed boot or played backwards");
        fast.advance(delay);
        check(live.state().ball == fast.state().ball &&
              std::get<fm::Pass>(live.state().control).to == 6 &&
              std::get<fm::Pass>(fast.state().control).to == 6, "In-flight step divergence");
        for (int i=0; i<160; ++i) live.advance();
        fast.advance(160);
        check(live.state().players == fast.state().players && live.state().ball == fast.state().ball &&
              std::get<fm::Possession>(live.state().control).owner == 6 &&
              std::get<fm::Possession>(fast.state().control).owner == 6, "Delivery diverged");
        fm::Match aligned;
        check(aligned.passTo(6),"First-touch setup pass failed");
        while(aligned.state().ticks<360 && aligned.events().back().kind!=fm::EventKind::passReceived) aligned.advance();
        check(aligned.events().back().kind==fm::EventKind::passReceived,"First-touch setup never reached the boot");
        fm::Match reverseShot;
        auto receive = [&](int receiver) {
            check(reverseShot.passTo(receiver),"Reverse-shot setup pass was rejected");
            for (int step=0; step<400; ++step) {
                reverseShot.advance();
                const auto* possession=std::get_if<fm::Possession>(&reverseShot.state().control);
                if (possession && possession->owner==receiver) return;
            }
            throw std::runtime_error("Reverse-shot setup pass never arrived");
        };
        receive(6);
        receive(9);
        check(reverseShot.state().facing->at(9).x<0 && reverseShot.shootAt(34) &&
              reverseShot.state().score.shots[0]==0,"Back-to-goal receiver shot before turning");
        fm::Point origin{};
        for (int step=0; step<240 && reverseShot.state().score.shots[0]==0; ++step) {
            origin=reverseShot.state().ball;
            reverseShot.advance();
        }
        const auto shotFace=reverseShot.state().facing->at(9);
        const auto shotLine=fm::footwork::towards(origin,{fm::pitchLength,34},shotFace);
        check(std::holds_alternative<fm::Shot>(reverseShot.state().control) &&
              shotFace.x*shotLine.x+shotFace.y*shotLine.y>=.978f &&
              fm::footwork::bootDistance(reverseShot.state().players[9],shotFace,origin)<=fm::footwork::footReach,
              "Back-to-goal receiver failed to turn and shoot from the boot");
        const auto inbound=aligned.state().facing->at(6);
        const auto at=aligned.state().ball;
        const float aim=at.y+(fm::pitchLength-at.x)*inbound.y/inbound.x;
        check(aligned.shootAt(aim) && std::holds_alternative<fm::Shot>(aligned.state().control),
              "An aligned first-time shot waited for a redundant turn");
        live.advance(fm::halfTicks);
        check(live.state().phase == fm::Phase::halfTime && live.state().ticks == fm::halfTicks,
              "Half-time overshoot");
        check(!live.passTo(3), "Pass accepted during interval");
        live.advance(600);
        check(live.state().ticks == fm::halfTicks && live.startSecondHalf(), "Bad restart");
        check(!live.startSecondHalf() && std::get<fm::Possession>(live.state().control).owner == 20 &&
              live.state().players[0].x > fm::pitchLength/2, "Incorrect second kickoff");
        live.advance(fm::halfTicks + 500);
        check(live.state().phase == fm::Phase::fullTime && live.state().ticks == 2*fm::halfTicks,
              "Full-time overshoot");
        live.advance();
        check(!live.passTo(14) && !live.startSecondHalf() && live.state().ticks == 2*fm::halfTicks,
              "Finished match mutated");
        std::cout << "Reverse pass released after "<<delay<<" ticks; boot contact, facing and fixed-step replay verified\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
