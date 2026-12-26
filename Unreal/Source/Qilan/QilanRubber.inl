// Included inside QSlate. Normal impulses below are mass-specific [m/s].
// A sphere pinched between cushion and bed has two separate slip vectors.
// Integrate compression and recovery by normal work, keeping v_z=0. The
// nose height, path queries, render mesh and physical contact agree.
// Model follows the two-contact picture of Mathavan, Jackson & Parkin
// (2010, doi:10.1243/09544062JMES1964). This is a pool approximation.
struct Rebound {
    V Speed,Roll;
    double Side;
    static constexpr double H=(NoseHeight-Radius)/Radius;
    static constexpr double RubberDrag=.14,BedDrag=.194;
    static constexpr int Slices=18;
    static Rebound Solve(V Incident,V N,V Spin,double Omega,int Pieces=Slices){
        const V T=N.Turn();
        double X=Incident.Dot(N),Y=Incident.Dot(T);
        if(X>=-1.e-9)return {Incident,Spin,Omega};
        double P=Spin.Dot(N),Q=Spin.Dot(T),W=Omega;
        const double A=CushionReach/Radius;
        const double Step=-X/(A*Pieces);
        // The high speed branch is a bounded loss model outside the
        // published low-speed regime. The rail cannot launch the ball.
        const double E=.98-.023*Clamp(-X-2.5,0.,5.);
        double Work=0.;
        bool Compressing=true;
        for(int K=0;K<3*Pieces+4;++K){
            const double Down=H*Step,Push=A*Step;
            // S is upwards along the rubber face. J runs along the rail.
            // B is the bed's own tangential impulse. A shared Coulomb disk
            // limits each interface; opposing slip must not overshoot stick.
            V B;
            double S=0.,J=0.;
            for(int It=0;It<3;++It){
                const double Tendency=(H*(X+Push)+P+(H-2.5)*B.X)/(2.5+H*H);
                const double Along=(Y+H*Q-A*W+(1.-2.5*H)*B.Y)/3.5;
                const V Contact=V{-Tendency,-Along}.Limit(RubberDrag*Step);
                S=Contact.X;J=Contact.Y;
                const double Load=Down-A*S;
                B=(V{P-X-Push+(2.5-H)*S,Q-Y-(1.-2.5*H)*J}/3.5).Limit(BedDrag*Load);
            }
            const double DX=Push+H*S+B.X;
            const double DY=J+B.Y;
            const double DP=2.5*(S-B.X);
            const double DQ=2.5*(H*J-B.Y);
            const double DW=-2.5*A*J;
            // Work = integral of normal velocity times impulse. Split
            // both zero velocity and separation within the increment.
            double F=1.;
            bool Last=false,Change=false;
            if(Compressing){
                if(X+DX>=-1.e-12){F=Unit(-X/DX);Change=true;}
                Work-=Push*F*(X+.5*F*DX);
            }else{
                const double Gain=Push*(X+.5*DX);
                if(Gain>=Work){
                    const double Term=std::max(0.,Work/Push);
                    F=Unit((2.*Term)/std::max(1.e-15,X+std::sqrt(X*X+2.*DX*Term)));
                    Last=true;
                }else Work-=Gain;
            }
            X+=DX*F;Y+=DY*F;P+=DP*F;Q+=DQ*F;W+=DW*F;
            if(Last)break;
            if(Change){Compressing=false;X=0.;Work*=E*E;}
        }
        return {N*X+T*Y,N*P+T*Q,W};
    }
};
// A zero-topspin overload keeps standalone checks of glancing shots simple.
inline V RailImpulse(V Velocity,V N,double Spin,double& JT){
    const auto Out=Rebound::Solve(Velocity,N,{},Spin);
    JT=(Out.Speed-Velocity).Dot(N.Turn());
    return Out.Speed-Velocity;
}
