// Independent reference implementation for QilanScore.cpp, lengths in cm.
// Include after QMusic::Facing at file scope. FHand fields and hookup in README.
namespace QMusic
{
// IndexInPiece already follows events consumed by StepPiece this frame.
// Only a resting programme bow may look ahead. Never start an attack, move
// the score cursor, or ask for a pressure/slide as if it were a new stroke.
template<class Event, SIZE_T Count>
static int UpcomingBow(const Event (&Sheet)[Count], int Cursor, int Millis)
{
    if (Millis < 0 || Cursor < 0) return -1;
    for (; Cursor < int(Count); ++Cursor)
    {
        const auto& E = Sheet[Cursor];
        if (E.Millis > Millis + 160) break;
        if (E.Millis > Millis && E.Inst == QScore::Violin && E.Kind == 0)
            return E.Key >= 0 && E.Key < 4 ? E.Key : -1;
    }
    return -1;
}
template<class Hand>
static void DriveViolinBow(Hand& T, bool AtViolin, double Dt, int Preview = -1)
{
    if (!AtViolin && T.BowRack <= 0.) return;
    const bool Down = AtViolin && T.Holding && T.Selected >= 0 && T.Selected < 4;
    constexpr double HalfCycle = 3.14159265358979323846;
    auto Smooth = [](double V)
    {
        const double U = FMath::Clamp(V, 0., 1.);
        return U*U*(3.-2.*U);
    };
    auto Move = [](double V, double Target, double Distance)
    {
        if (V < Target) return FMath::Min(Target, V+Distance);
        return FMath::Max(Target, V-Distance);
    };
    // Only state is integrated. Evaluate the rigid transform once per frame.
    // Mid-pickup reversals follow exactly the same curve in either direction.
    for (double Time = FMath::Clamp(Dt, 0., 1.2); Time > 1.e-9; )
    {
        const double Step = FMath::Min(.003, Time);
        Time -= Step;
        if (T.BowRack < 1.)
        {
            T.BowRack = Move(T.BowRack, AtViolin ? 1. : 0., Step/(AtViolin ? .48 : .57));
            if (T.BowRack == 0.) break;
            continue;
        }
        // Preview cannot lower the bow. Move only after the old string
        // has been cleared by the same 12 mm lift as in manual play.
        const double Ready = Preview >= 0 && Preview < 4 ? double(Preview) : T.BowLane;
        const double Lane = Down ? double(T.Selected) : (AtViolin ? Ready : 1.);
        // First unload the hair, then slew between adjacent inclinations.
        // A new request can reverse the slew at any point without touching
        // an intermediate course or restarting the pickup.
        const bool Land = Down && T.BowLane == Lane;
        T.BowTouch = Move(T.BowTouch, Land ? 1. : 0., Step/(Land ? .024 : .019));
        if (T.BowTouch == 0.) T.BowLane = Move(T.BowLane, Lane, Step/.038);
        if (Down)
        {
            T.BowPhase += (1.84 + 2.39*T.Strength)*Step*Smooth(T.BowTouch);
            if (T.BowPhase >= 2.*HalfCycle) T.BowPhase -= 2.*HalfCycle;
        }
        else
        {
            // Do not interpolate a world point between two swept positions.
            // Re-centre the hair in its own frame before traversing the rack.
            const double Zero = FMath::RoundToInt(T.BowPhase/HalfCycle)*HalfCycle;
            T.BowPhase = Move(T.BowPhase, Zero, 6.7*Step);
            if (!AtViolin && T.BowPhase == Zero && T.BowTouch == 0. && T.BowLane == 1.)
            {
                T.BowPhase = 0.;
                T.BowRack = Move(T.BowRack, 0., Step/.57);
            }
        }
    }

    FVector Point;
    FQuat Frame;
    if (T.BowRack < 1.)
    {
        const auto& D = T.Poses[1];
        const auto& Home = T.Rest;
        const FVector U = Home.Axis.GetSafeNormal2D();
        const FVector Up = FVector::UpVector;
        const FVector V = FVector::CrossProduct(Up,U);
        const double K = Smooth((T.BowRack-.09)/.91);
        const FVector From = Home.At + Up*(7.2*Smooth(T.BowRack/.18));
        const FVector To = D.At + D.Normal*1.2;
        const FVector Arc = U*5.6 + V*(21.5+20.2*K) + Up*18.5;
        Point = FMath::Lerp(From,To,K) + Arc*(4.*K*(1.-K));
        Frame = FQuat::Slerp(Facing(Home.Axis,Home.Normal), Facing(D.Axis,D.Normal), K).GetNormalized();
    }
    else
    {
        const int Left = FMath::Min(int(T.BowLane), 2);
        const auto& A = T.Poses[Left];
        const auto& B = T.Poses[Left+1];
        const double K = Smooth(T.BowLane - Left);
        Frame = FQuat::Slerp(Facing(A.Axis,A.Normal), Facing(B.Axis,B.Normal), K).GetNormalized();
        const double Advance = FMath::Lerp(A.Stroke,B.Stroke,K)*FMath::Sin(T.BowPhase);
        const double Air = 1.2*(1.-Smooth(T.BowTouch));
        Point = FMath::Lerp(A.At,B.At,K) + Frame.GetAxisZ()*Air + Frame.GetAxisX()*Advance;
    }
    T.Mesh->SetRelativeTransform(FTransform(Frame,Point));
}
}
