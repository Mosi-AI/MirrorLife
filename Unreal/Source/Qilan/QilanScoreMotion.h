#pragma once
// Metric rig coefficients are stored in scorestage. This component evaluates
// their dimensionless physical stroke, not audio pitch or an audio-rate sine.
// Input is event-driven. Split Step at an input timestamp if it lies in a frame.
#include <cmath>
#include <cstdint>
#include "QilanScoreSway.h"

namespace QScore
{
struct FMotion
{
private:
    // Order and per-instrument slot counts mirror scoreplan.KEYS / OPEN.
    static constexpr int Begin[8] = {0, 91, 103, 109, 113, 157, 178, 182};
    static constexpr int Count = Begin[7];
    static constexpr int Zheng = 5;
    static constexpr int Drums = 1;
    static constexpr int BendCount = Begin[Zheng+1] - Begin[Zheng];
    static constexpr double Circle = 6.283185307179586476925286766559;

    enum class EPhase : std::uint8_t
    {
        Rest, ResetStroke, Approach, Contact, Depressed, Return, Swing
    };
    enum class EKind : std::uint8_t
    {
        Key, PianoPedal, FootHat, Kick, Membrane, Rim, Bar, Plucked, Bowed, Brass, MutedWire
    };

    struct FChannel
    {
        double Value = 0.0;
        double From = 0.0;
        double Target = 0.0;
        double Age = 0.0;
        double Span = 0.0;
        double Peak = 0.0;
        double ApproachTime = 0.0;
        double ContactTime = 0.0;
        double Rate = 0.0;
        double Quadrature = 0.0;
        EPhase Phase = EPhase::Rest;
        EKind Kind = EKind::Key;
        bool Held = false;
    };

    struct FPressure
    {
        double Value = 0.0;
        double Velocity = 0.0;
        double Goal = 0.0;
    };

    FChannel Channels[Count]{};
    FPressure Left[BendCount]{};

    static constexpr bool Valid(int Instrument, int Slot) noexcept
    {
        return Instrument >= 0 && Instrument < 7 && Slot >= 0 &&
               Slot < Begin[Instrument+1] - Begin[Instrument];
    }

    static constexpr double Limit(double X, double Lo, double Hi) noexcept
    {
        return X < Lo ? Lo : (X > Hi ? Hi : X);
    }

    static constexpr bool Sustained(EKind Kind) noexcept
    {
        return Kind == EKind::Key || Kind == EKind::PianoPedal || Kind == EKind::FootHat;
    }

    static constexpr bool Elastic(EKind Kind) noexcept
    {
        return Kind == EKind::Plucked || Kind == EKind::Bar ||
               Kind == EKind::Bowed || Kind == EKind::Membrane;
    }

    static void Segment(FChannel& C, EPhase Phase, double Target, double Duration) noexcept
    {
        C.Phase = Phase;
        C.From = C.Value;
        C.Target = Target;
        C.Age = 0.0;
        C.Span = Duration;
    }

    static void Recover(FChannel& C) noexcept
    {
        // Keep a small, steady bow load while the finger is down. Hammer,
        // plectrum and mallet impacts are one-shots, even on a long press.
        const double Load = (C.Kind == EKind::Bowed && C.Held) ? 0.235*C.Peak : 0.0;
        Segment(C, EPhase::Return, Load, 0.0);
    }

    static void Start(FChannel& C, EKind Kind, double Strength,
                      double Approach, double Contact, double ReturnRate) noexcept
    {
        C.Kind = Kind;
        C.Peak = Strength;
        C.ApproachTime = Approach;
        C.ContactTime = Contact;
        C.Rate = ReturnRate;
        C.Held = true;
        // Short repeat: let the jack or the beater recover part of its travel
        // before the new blow. Both transitions start at the present position.
        if (C.Value > 0.56*Strength && C.Value > 0.05)
        {
            const bool Mechanism = Sustained(Kind) || Kind == EKind::Kick;
            const double Wait = Kind == EKind::Kick ? 0.021 : (Mechanism ? 0.015 : 0.009);
            Segment(C, EPhase::ResetStroke, Strength*(Mechanism ? 0.43 : 0.19), Wait);
        }
        else
        {
            Segment(C, EPhase::Approach, Strength, Approach);
        }
    }

    static void Impulse(FChannel& C, double Strength, double Hertz, double Decay) noexcept
    {
        // This is the low-frequency angular mode of a suspended cymbal. The
        // decaying sine/cosine pair is advanced by the exact rotation matrix.
        // Bound its energy before applying an impulse, never after rendering.
        C.Kind = EKind::Brass;
        C.Phase = EPhase::Swing;
        C.Rate = Decay;
        C.Span = Circle*Hertz;
        const double QMax = std::sqrt(Limit(1.0-C.Value*C.Value,0.0,1.0));
        C.Quadrature = Limit(C.Quadrature + Strength, -QMax, QMax);
    }

    static void Advance(FChannel& C, double Dt) noexcept
    {
        if (C.Phase == EPhase::Rest || C.Phase == EPhase::Depressed) return;
        if (C.Phase == EPhase::Swing)
        {
            const double A = C.Span * Dt;
            const double K = std::exp(-C.Rate*Dt);
            const double U = std::cos(A)*K;
            const double V = std::sin(A)*K;
            const double X = C.Value*U + C.Quadrature*V;
            C.Quadrature = C.Quadrature*U - C.Value*V;
            C.Value = X;
            if (C.Value*C.Value + C.Quadrature*C.Quadrature < 1.e-10) C = FChannel{};
            return;
        }
        // Advance to exact internal event boundaries. One large frame can
        // contain the entire approach, contact and receding part of a blow.
        for (int Stage=0; Stage<4; ++Stage)
        {
            if (C.Phase == EPhase::Return)
            {
                C.Age += Dt;
                const double U = C.Age*C.Rate;
                const bool Spring = Elastic(C.Kind);
                // One small counterstroke, down to -exp(-pi) of the peak,
                // then stop at its second zero. Do not replay acoustic cycles.
                if (U >= (Spring ? 0.875*Circle : 13.0))
                {
                    C.Value = C.Target;
                    C.Phase = C.Target > 0.0 ? EPhase::Depressed : EPhase::Rest;
                }
                else
                {
                    const double Shape = Spring ? std::cos(U)+std::sin(U) : 1.0+U;
                    C.Value = C.Target + (C.From-C.Target)*std::exp(-U)*Shape;
                }
                return;
            }
            const double Remaining = C.Span-C.Age;
            if (Dt < Remaining)
            {
                C.Age += Dt;
                const double U = C.Age/C.Span;
                const double Eased = U*U*(3.0-2.0*U);
                C.Value = C.From + (C.Target-C.From)*Eased;
                return;
            }
            Dt -= Remaining;
            C.Value = C.Target;
            if (C.Phase == EPhase::ResetStroke)
            {
                Segment(C,EPhase::Approach,C.Peak,C.ApproachTime);
            }
            else if (C.Phase == EPhase::Approach)
            {
                Segment(C,EPhase::Contact,C.Peak,C.ContactTime);
            }
            else if (C.Held && Sustained(C.Kind))
            {
                C.Phase = EPhase::Depressed;
                return;
            }
            else
            {
                Recover(C);
            }
        }
    }

    static void AdvancePressure(FPressure& P, double Dt) noexcept
    {
        if (P.Value == P.Goal && P.Velocity == 0.0) return;
        // Exact critically damped solution with position and velocity carried
        // across successive pressure events. The bridge and end nut stay fixed.
        constexpr double Rate = 62.0;
        const double Error = P.Value-P.Goal;
        const double B = P.Velocity + Rate*Error;
        const double K = std::exp(-Rate*Dt);
        P.Value = Limit(P.Goal + K*(Error+B*Dt),0.0,1.0);
        P.Velocity = K*(P.Velocity-Rate*B*Dt);
        if (std::fabs(P.Value-P.Goal) < 1.e-7 && std::fabs(P.Velocity) < 1.e-5)
        {
            P.Value = P.Goal;
            P.Velocity = 0.0;
        }
    }

public:
    void Reset() noexcept
    {
        for (auto& C : Channels) C = FChannel{};
        for (auto& P : Left) P = FPressure{};
    }

    // A real body that depresses a key and triggers a voice has one surface.
    // Do not let a second, synthetic hammer animation overtake that surface.
    void FollowPassiveKey(int Slot,double Position) noexcept
    {
        if(Slot<0||Slot>=88||!std::isfinite(Position))return;
        FChannel& C=Channels[Begin[0]+Slot];
        if(C.Kind!=EKind::Key||!C.Held)return;
        C.Value=Limit(Position,0.,1.);
        C.Phase=EPhase::Depressed;
    }

    // Only between a successful electric-string Strike and its first Step.
    // No rescaling of the sampler, MIDI velocity, manual pitch or other channels.
    void ShapePluck(int Instrument,int Slot,double Peak) noexcept
    {
        if((Instrument!=2&&Instrument!=6)||!Valid(Instrument,Slot)||!(Peak>=0.&&Peak<=1.))return;
        FChannel& C=Channels[Begin[Instrument]+Slot];
        if(C.Kind!=EKind::Plucked||!C.Held||C.Age!=0.||
           (C.Phase!=EPhase::Approach&&C.Phase!=EPhase::ResetStroke))return;
        Start(C,EKind::Plucked,Peak,C.ApproachTime,C.ContactTime,C.Rate);
    }

    void DampenWire(int Instrument,int Slot) noexcept
    {
        if((Instrument!=2&&Instrument!=6)||!Valid(Instrument,Slot))return;
        FChannel& C=Channels[Begin[Instrument]+Slot];
        if(C.Kind!=EKind::Plucked||C.Phase==EPhase::Rest)return;
        // Smooth monotone recovery from current position. Critical response
        // (1+u) exp(-u) is 0.001 after FConcert::Stop's 93 ms release.
        C.Kind=EKind::MutedWire;
        C.Held=false;
        C.Rate=9.233413476/.093;
        Segment(C,EPhase::Return,0.,0.);
    }

    // The sound and note lifecycle remain in FConcert. Preserve the existing
    // oscillator displacement and apply only the change in angular velocity.
    bool SwayPlate(int Slot,double Drive) noexcept
    {
        const auto P=Sway::Plate(Slot);
        if(P.InertiaKgM2==0.||!(Drive>=-1.&&Drive<=1.))return false;
        if(Slot==10)Slot=9;
        Impulse(Channels[Begin[Drums]+Slot],Drive,P.Hz,P.DampingPerS);
        return true;
    }

    void Strike(int Instrument, int Slot, float Velocity01) noexcept
    {
        if (!Valid(Instrument,Slot) || !std::isfinite(Velocity01)) return;
        if (Velocity01 <= 0.0f)
        {
            Lift(Instrument,Slot);
            return;
        }
        const double V = Limit(Velocity01,0.,1.);
        const double Impact = std::sqrt(V);
        FChannel& C = Channels[Begin[Instrument]+Slot];
        switch (Instrument)
        {
        case 0:
            if (Slot < 88)
            {
                // A soft key still travels to the bed, just more slowly.
                const double High = static_cast<double>(Slot)/87.;
                Start(C,EKind::Key,1.,0.052-0.027*V-0.003*High,0.009,70.+17.*High);
            }
            else
            {
                const double Mass = static_cast<double>(Slot-88);
                Start(C,EKind::PianoPedal,1.,0.092-0.037*V+0.009*Mass,0.012,49.-4.*Mass);
            }
            break;
        case Drums:
            switch (Slot)
            {
            case 0: // Kick, shaft, connector and membrane all share one stroke.
                Start(C,EKind::Kick,1.,0.058-0.029*V,0.014,49.+13.*V);
                break;
            case 1:
                Start(C,EKind::Membrane,Impact,0.017-0.006*V,0.005,43.);
                break;
            case 2: case 3: case 4:
                Start(C,EKind::Membrane,Impact,0.014+0.002*Slot,0.006,43.-3.4*Slot);
                break;
            case 5: // Lower hat compliance. The top hat is on the pedal rod.
                Impulse(C,Impact*0.86,3.35,8.4);
                break;
            case 6:
                Start(C,EKind::FootHat,1.,0.068-0.035*V,0.015,53.);
                break;
            case 7:
                Impulse(C,Impact,2.48,4.15);
                break;
            case 8:
                Impulse(C,Impact,2.14,3.35);
                break;
            case 9: case 10: // Bow and bell excite one physical ride cymbal.
                Impulse(Channels[Begin[Drums]+9],Impact*(Slot==10 ? 0.43 : 0.92),1.86,3.06);
                break;
            case 11:
                Start(C,EKind::Rim,Impact,0.014,0.006,74.);
                break;
            default:
                break;
            }
            break;
        case 2: // Guitar.
            Start(C,EKind::Plucked,Impact,0.030-0.011*V,0.003,23.5+Slot*1.55);
            break;
        case 3: // Violin.
            Start(C,EKind::Bowed,Impact,0.040-0.014*V,0.007,20.+Slot*1.8);
            break;
        case 4: // Xylophone bars.
            Start(C,EKind::Bar,Impact,0.017-0.005*V,0.005,30.+Slot*0.26);
            break;
        case Zheng:
            Start(C,EKind::Plucked,Impact,0.034-0.012*V,0.004,19.5+Slot*0.64);
            break;
        case 6: // Bass.
            Start(C,EKind::Plucked,Impact,0.039-0.014*V,0.005,16.8+Slot*1.6);
            break;
        default:
            break;
        }
    }

    void Lift(int Instrument, int Slot) noexcept
    {
        if (!Valid(Instrument,Slot)) return;
        FChannel& C = Channels[Begin[Instrument]+Slot];
        if (!C.Held) return;
        C.Held = false;
        // A down/up in one dispatch still completes its mechanical contact.
        if (C.Phase == EPhase::Depressed ||
            (C.Phase == EPhase::Return && C.Kind == EKind::Bowed && C.Target > 0.0))
        {
            Recover(C);
        }
    }

    void Bend(int Instrument, int Slot, float Pressure01) noexcept
    {
        // Left-hand zheng pressure is independent of a right-hand note-off.
        // Release this input explicitly with Bend(Zheng, Slot, 0.f).
        if (Instrument != Zheng || !Valid(Instrument,Slot) || !std::isfinite(Pressure01)) return;
        Left[Slot].Goal = Limit(Pressure01,0.,1.);
    }

    void Step(double DtSeconds) noexcept
    {
        if (DtSeconds <= 0.0 || !std::isfinite(DtSeconds)) return;
        // All free responses are fully settled well before eight seconds.
        // Analytical stepping consumes a long pause instead of replaying it.
        const double Dt = DtSeconds < 8.0 ? DtSeconds : 8.0;
        for (auto& C : Channels) Advance(C,Dt);
        for (auto& P : Left) AdvancePressure(P,Dt);
    }

    [[nodiscard]] double Amount(int Instrument, int Slot, bool IsBend) const noexcept
    {
        if (!Valid(Instrument,Slot)) return 0.0;
        if (IsBend) return Instrument == Zheng ? Left[Slot].Value : 0.0;
        if (Instrument == Drums && Slot == 10) Slot = 9;
        const FChannel& C = Channels[Begin[Instrument]+Slot];
        if (Instrument == Drums && Slot == 5)
        {
            // The descending upper cymbal limits the free tilt of the lower.
            // A single small compression at the seat couples foot to lower hat.
            const double Pedal = Channels[Begin[Drums]+6].Value;
            const double U = Limit((Pedal-0.72)/0.28,0.,1.);
            const double Seat = 0.15*(4.*U*(1.-U));
            return Limit(C.Value*(1.-0.86*U)+Seat,-1.,1.);
        }
        return Limit(C.Value,-1.,1.);
    }
};
} // namespace QScore
