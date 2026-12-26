// In QRally: same metres, time base and racket frame as Match::step.
// Forward kinematics and contact use a common rigid frame for every link.
struct RobotBind { int group; V p,u,n; };
#include "RobotRallyBind.inl"
struct RobotAxes
{
    V p{},x{1.,0.,0.},y{0.,1.,0.},z{0.,0.,1.};
    V dir(V v)const{return x*v.x+y*v.y+z*v.z;}
    V place(V v)const{return p+dir(v);}
    static RobotAxes segment(V p0,V p1,V normal){
        const V up=unit(p1-p0);
        const V across=unit(up.cross(normal),{1.,0.,0.});
        return {p0,across,up,across.cross(up)};
    }
    static RobotAxes turn(V pivot,double yaw,double pitch){
        const double s=std::sin(yaw),c=std::cos(yaw),u=std::sin(pitch),v=std::cos(pitch);
        return {pivot,{c,s,0.},{-s*v,c*v,u},{s*u,-c*u,v}};
    }
};

// Both bodies solve in their own frame facing +Y. A half-turn (not a
// reflection) maps the near body back into the shared playing coordinates.
inline V robotTurn(V v,bool nearSide){return nearSide?V{-v.x,-v.y,v.z}:v;}
inline RobotAxes robotGrip(const Pose& bat,bool nearSide){
    const V u=robotTurn(bat.handle,nearSide),n=robotTurn(bat.normal,nearSide);
    return {robotTurn(bat.p,nearSide)+u*.1205,u,u.cross(n),n*(-1.)};
}

// Galbot's middle leg can fold backwards, moving both shoulders away
// from the tucked racket without shifting the wheels on the floor.
inline double robotKnee(V wrist,double line){
    const V span=GalbotHip-GalbotKnee;
    const double gap=wrist.y-line-GalbotShoulder.y;
    const double travel=.162*std::tanh((gap-.334)/.201);
    const double angle=std::atan2(span.y,span.z);
    return angle-std::asin((span.y+travel)/std::sqrt(span.sq()));
}
inline V robotShift(double pitch){
    return RobotAxes::turn(GalbotKnee,0.,pitch).place(GalbotHip-GalbotKnee)-GalbotHip;
}

struct RobotTrack
{
    bool enabled=false,primed=false;
    double offset=0.,speed=0.,look=0.,tilt=0.;
    // A 600 mm base fits on the sprung floor ahead of the preserved supply
    // rail. Its forward edge remains 341 mm away from the tabletop.
    static constexpr double LineY=-2.018;
    void follow(const Pose& bat,V ball,bool nearSide,double dt,double ahead=0.,double mixAhead=0.){
        if(!enabled){primed=false;return;}
        const auto grip=robotGrip(bat,nearSide);
        const V wrist=grip.place(GalbotCuff);
        const V shift=robotShift(robotKnee(wrist,LineY));
        const V relative=wrist-(V{0.,LineY,-Height}+GalbotShoulder+shift);
        const double span=relative.y*relative.y+relative.z*relative.z;
        // A damped sideways pursuit lets the arms get to the ball first.
        // Only the remaining reachable interval constrains the chassis.
        constexpr double MaxReach=GalbotUpper+GalbotLower-.012;
        const double room=std::sqrt(std::max(0.,MaxReach*MaxReach-span));
        const double low=std::max(-.877,relative.x-room);
        const double high=std::min(nearSide?1.008:.837,relative.x+room);
        const double lane=robotTurn(bat.p,nearSide).x;
        const double target=bound(.143+.688*(lane+(ahead-lane)*mixAhead),-.765,nearSide?.926:.766);
        const double previous=offset;
        if(!primed || dt<=0.){
            speed=0.;offset=target;
        }else{
            const double a=bound(135.*(target-offset)-21.*speed,-8.4,8.4);
            speed=bound(speed+a*dt,-1.92,1.92);
            offset+=speed*dt;
        }
        if(high>=low)offset=bound(offset,low,high);
        else offset=high;
        if(primed && dt>0.)speed=bound((offset-previous)/dt,-1.92,1.92);
        const V sight=robotTurn(ball,nearSide)-(V{offset,LineY,-Height}+GalbotHead+shift);
        const double desired=bound(std::atan2(-sight.x,std::max(.12,sight.y)),-.63,.63);
        const double down=bound(std::atan2(sight.z,std::sqrt(sight.x*sight.x+sight.y*sight.y)),-.46,.16);
        if(primed && dt>0.){
            look+=bound((desired-look)*15.,-2.82,2.82)*dt;
            tilt+=bound((down-tilt)*13.,-1.91,1.91)*dt;
        }else{look=desired;tilt=down;}
        primed=true;
    }
};

struct RobotPose
{
    RobotAxes frame[8];
    RobotAxes spareTool;
    bool nearSide;
    RobotPose(const Pose& bat,const RobotTrack& motion,bool local):nearSide(local){
        const V floor{motion.offset,RobotTrack::LineY,-Height};
        const auto grip=robotGrip(bat,local);
        const V wrist=grip.place(GalbotCuff);
        const double pitch=robotKnee(wrist,RobotTrack::LineY);
        const V shift=robotShift(pitch);
        const V shoulder=floor+GalbotShoulder+shift;
        frame[6]=RobotAxes::turn(floor+GalbotKnee,0.,pitch);
        frame[7].p=floor+GalbotHip+shift;
        const V radial=wrist-shoulder;
        const double reach=std::sqrt(std::max(.00001,radial.sq()));
        const V forward=radial*(1./reach);
        const double t=(GalbotUpper*GalbotUpper-GalbotLower*GalbotLower+reach*reach)/(2.*reach);
        const double h=std::sqrt(std::max(0.,GalbotUpper*GalbotUpper-t*t));
        // On a backhand the elbow passes in front of the breastplate.
        // Holding the neutral pole for this reach would cut through the torso.
        const double crossBody=ease((radial.x-.05)/.33);
        const V pole{-.93,-.68+1.54*crossBody,-.82};
        const V otherSide=unit(pole-forward*pole.dot(forward),{-1.,0.,0.});
        const V elbow=shoulder+forward*t+otherSide*h;
        const V hinge=unit((elbow-shoulder).cross(wrist-elbow),{0.,0.,1.});
        frame[0].p=floor;
        // The elbow stays beside the body. Its lead follows the existing
        // damped gaze and weight transfer, without driving the playing hand.
        // Let the free elbow lead out of the backhand sweep. Translate
        // neither pivot, and keep the non-playing forearm at its rest pitch.
        const double crossGuard=ease((robotTurn(bat.p,local).x-floor.x+.08)/.39);
        const double spareYaw=-.404+.054*motion.look-.255*crossGuard;
        const double sparePitch=-.390+.058*motion.tilt+.032*pitch;
        frame[1]=RobotAxes::turn(floor+GalbotSpare+shift,spareYaw,sparePitch);
        // The last three wrist axes share a pivot. Open the wrist in the
        // forearm plane, leaving a slight relaxed angle at the fingertips.
        const V cuff=GalbotParts[7].p;
        if(crossGuard>0.){
            const V roll=unit(frame[1].dir(cuff-GalbotParts[10].p));
            const double a=-.445*crossGuard,sa=std::sin(a),ca=std::cos(a);
            auto clear=[&](V& v){v=v*ca+roll.cross(v)*sa+roll*(roll.dot(v)*(1.-ca));};
            clear(frame[1].x);clear(frame[1].y);clear(frame[1].z);
        }
        const V axis=unit((GalbotParts[6].p-cuff).cross(cuff-GalbotParts[10].p));
        const double bend=1.393-.055*motion.tilt;
        const double c=std::cos(bend),s=std::sin(bend);
        const auto lifted=[&](V v){
            return frame[1].dir(v*c+axis.cross(v)*s+axis*(axis.dot(v)*(1.-c)));
        };
        spareTool={frame[1].place(cuff)-lifted(cuff),lifted({1.,0.,0.}),
                   lifted({0.,1.,0.}),lifted({0.,0.,1.})};
        frame[2]=RobotAxes::segment(shoulder,elbow,hinge);
        frame[3]=RobotAxes::segment(elbow,wrist,hinge);
        frame[4]=grip;
        frame[5]=RobotAxes::turn(floor+GalbotHead+shift,motion.look,motion.tilt);
    }
    RobotAxes part(int index)const{
        const auto& b=GalbotParts[index];
        const auto& f=index<=7?spareTool:frame[b.group];
        const V x=unit(robotTurn(f.dir(b.u),nearSide));
        const V z=unit(robotTurn(f.dir(b.n),nearSide));
        return {robotTurn(f.place(b.p),nearSide),x,z.cross(x),z};
    }
    bool guard(Ball& ball,Trace trace)const{
        bool touch=false;
        auto capsule=[&](V a,V b,double radius){
            if(ball.bar(robotTurn(a,nearSide),robotTurn(b,nearSide),radius,trace))touch=true;
        };
        const auto& grip=frame[4];
        const V wrist=grip.place(GalbotCuff);
        capsule(frame[2].p,frame[3].p,.050);
        capsule(frame[3].p,wrist,.047);
        capsule(wrist,grip.place({0.,-.077,0.}),.039);
        for(double offset:{-.021,.021})
            capsule(grip.place({0.,-.057,offset}),grip.place({0.,.023,offset}),.008);
        const auto& spare=frame[1];
        const V freeElbow=spare.place(GalbotParts[10].p);
        const V freeCuff=spare.place(GalbotParts[7].p);
        const V freeTip=spareTool.place((GalbotParts[0].p+GalbotParts[3].p)*.5);
        capsule(spare.p,freeElbow,.049);
        capsule(freeElbow,freeCuff,.045);
        capsule(freeCuff,freeTip,.050);
        const auto& body=frame[0];
        capsule(frame[7].place({0.,-.016,.097}),frame[7].place({0.,-.011,.49}),.134);
        capsule(frame[5].p,frame[5].place({0.,.018,.074}),.075);
        capsule(body.place({0.,.11,.20}),body.place({0.,-.094,.554}),.085);
        capsule(frame[6].p,frame[7].p,.087);
        const V foot=body.place({0.,0.,0.});
        const V at=robotTurn(ball.p,nearSide)-foot;
        const double d=std::sqrt(at.x*at.x+at.y*at.y);
        if(d<.319 && at.z<.30){
            const double scale=d>.298?.298/d:1.;
            if(ball.obstacle(robotTurn(foot+V{at.x*scale,at.y*scale,bound(at.z,.015,.278)},nearSide),
                             0.,.49,trace))touch=true;
        }
        return touch;
    }
};
