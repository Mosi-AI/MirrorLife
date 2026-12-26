#include "replay.hpp"
#include "shot.hpp"

#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace QRally;

namespace {
// Normal assertions disappear in Release. Keep these checks active.
void check(bool ok, const char* detail) {
    if (!ok) throw std::runtime_error(detail);
}

void contact() {
    const V localPoint{.426,-.773,.024};
    check((local(world(localPoint))-localPoint).sq()<1.e-25, "court coordinate round trip");
    check((world({})-V{24.75,.56,-6.27}).sq()<1.e-25, "table origin in residence");

    QClear::OBB box{{0.,0.,0.},{1.,1.,1.}}, stop{{5.,0.,0.},{1.,1.,1.}};
    QClear::Hit hit;
    QClear::sweep(box,{10.,0.,0.},stop,0.,hit);
    check(hit.blocked && std::abs(hit.t-.3)<1.e-12 && hit.normal.x<-.999,
          "swept box must stop before tunnelling through a fixed box");
    box.c.x=3.;
    QClear::Hit tangent;
    QClear::sweep(box,{0.,1.,0.},stop,0.,tangent);
    check(!tangent.blocked, "a tangent motion must remain possible");

    Ball b{{0.,.61,.3+Radius},{},{}};
    bool bounced=false;
    double peak=0.;
    for (int n=0;n<500;++n) {
        const V p=b.p;
        b.fly(Interval);
        if (!bounced && b.table(p)) {
            bounced=true;
            check(b.v.z>0., "flat table impulse");
        }
        if (bounced) {
            peak=std::max(peak,b.p.z-Radius);
            if (b.v.z<=0.) break;
        }
    }
    check(bounced && std::abs(peak-.230)<.001, "300 mm clear drop must rebound about 230 mm");
}

void controls() {
    Score score;
    check(score.service()==Home, "initial server");
    score.award(Home); score.award(Away);
    check(score.service()==Away, "serve changes after two points");
    for (int i=0;i<9;++i) { score.award(Home); score.award(Away); }
    check(!score.complete() && score.service()==Home, "10-10 must remain live");
    score.award(0);
    check(score.us==10 && score.them==10, "let must not award a point");
    score.award(Home);
    check(!score.complete() && score.service()==Away, "serve changes after one point at deuce");
    score.award(Home);
    score.award(Away);
    check(score.complete() && score.us==12 && score.them==10, "win by two and freeze the score");

    Match m;
    check(!m.cue() && m.why==StepUp, "cannot serve before taking the seat");
    m.occupy(true);
    m.supply(false);
    check(!m.cue() && m.why==NoFeed, "cannot serve with the court off");
    m.supply(true);
    check(m.cue() && m.option(Hold), "hold a serve");
    const V position=m.ball;
    m.tick(.6);
    check((m.ball-position).sq()==0. && m.impactTime==0., "pause freezes game time");
    check(m.option(Hold), "resume");
    m.tick(std::numeric_limits<double>::quiet_NaN());
    check(m.active() && m.impactTime==0., "ignore a non-finite frame duration");
    m.tick(1.6);
    check(m.paused && m.why==Deadline && m.points==0,"long frame cannot concede a point");
}

void policies() {
    const auto normal=experiment::prepare(Brush::Stroke::Normal);
    for (auto style : {Brush::Stroke::Normal, Brush::Stroke::Loop, Brush::Stroke::Chop}) {
        const auto plan=experiment::prepare(style);
        const auto t=experiment::run(plan,0.);
        check((normal.gate.v-t.incoming.v).sq()<1.e-20 && (normal.gate.p-t.incoming.p).sq()<1.e-20 &&
              (normal.gate.w-t.incoming.w).sq()<1.e-20, "each stroke must receive the same ball");
        check(t.hit && t.flight.offered() && !t.flight.kiss, "expected a clean bounce");
        check((plan.outgoing.v-t.outgoing.v).sq()<1.e-18, "unchanged paddle must match swing controller");
        if (style==Brush::Stroke::Loop) check(t.outgoing.w.x>300.,"topspin");
        if (style==Brush::Stroke::Chop) check(t.outgoing.w.x< -100.,"backspin");
    }
    const auto closed=experiment::run(normal,10.,12.);
    const auto opened=experiment::run(normal,12.,12.);
    check(closed.flight.kiss && !closed.flight.offered(), "10 degree offset must clip the net");
    check(!opened.flight.kiss && opened.flight.offered(), "12 degree offset must clear the net");
    check(std::abs(opened.flight.height-Net-Radius-.009859)<.0001, "two degree experiment clearance");
    check(replay::distance(opened.flight.landing,{.13220,-.60341,Radius})<.0002, "two degree experiment landing");
}

void exhibition() {
    Match m;
    m.occupy(true);
    for (int n=0;n<120*600 && m.phase!=Game;++n) m.exhibit(1./120.);
    check(m.score.complete() && m.phase==Game, "autonomous match reaches game point");
    check(m.impactId>60 && m.best>3 && m.points==m.score.us+m.score.them,
          "autonomous match must use real contacts and count rallies");
    for (int n=0;n<120*3 && m.phase==Game;++n) m.exhibit(1./120.);
    check(m.phase==Ready && m.points==0 && m.score.first==Away, "rematch alternates the first server");
}

void replayFixture(const std::filesystem::path& data) {
    const auto shots=replay::load(data);
    const int ids[]={35,39,43,47,51,55};
    check(shots.size()==6, "expected six returns");
    size_t i=0, packets=0;
    for (const auto& r: shots) {
        check(r.id==ids[i++], "unexpected impact ID");
        packets+=r.observations.size();
        const auto a=replay::reconstruct(r);
        check(a.passes(), "recording outside the original tolerances");
        check(a.predictionError<.0004 && a.sampleError<.00025, "measured flight no longer matches fixture");
        check(a.clearance>.089 && a.clearance<.155, "clearance outside six-shot range");
    }
    check(packets==43, "missing observed positions");
    auto changed=shots.front();
    changed.landing.x+=.03;
    check(!replay::reconstruct(changed).passes(), "prediction must detect a moved landing marker");
    changed=shots.front();
    changed.observations[1].centre.y+=.03;
    check(!replay::reconstruct(changed).passes(), "mid-flight observations must be checked");
}
}  // namespace

int main(int argc,char* argv[]) try {
    if (argc!=2) throw std::invalid_argument("Pass a replay fixture directory");
    contact();
    controls();
    policies();
    exhibition();
    replayFixture(argv[1]);
    std::cout << "Verified contacts, controls, scoring, three strokes, rematch and six recorded returns.\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "rally_tests: " << e.what() << '\n';
    return 1;
}
