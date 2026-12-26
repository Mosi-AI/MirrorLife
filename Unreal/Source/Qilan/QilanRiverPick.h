#pragma once
#include "QilanCavalry.h"

namespace QRiverPlace
{
    constexpr double Spacing=6.2;
    // Table-local coordinates, centimetres. From a seat the rim of a raised
    // man can mask the next intersection. Resolve only this narrow overlap.
    // Comparing angular centres keeps the same behaviour for every FOV and
    // screen size. Keep the glyph target fixed while the pick animation lifts.
    inline bool PreferKnot(QCavalry::Match& Game,int Blocker,int Square,
                           double EyeX,double EyeY,double EyeZ,double HitX,double HitY)
    {
        using namespace QCavalry;
        if(!Valid(Blocker) || !Valid(Game.Selected) || !In(Square) || Game.Result ||
           Game.Cpu() || Game.B.Grid[Square]>=0 || EyeZ<=2.5)return false;
        const int Stone=Game.B.Loc[Blocker];
        if(!In(Stone))return false;
        const double X=(File(Square)-4)*Spacing,Y=(Rank(Square)-4.5)*Spacing;
        const double U=HitX-X,V=HitY-Y;
        if(U*U+V*V>2.40*2.40)return false;
        const auto Centre=[=](double CX,double CY,double CZ)
        {
            const double A=CX-EyeX,B=CY-EyeY,C=CZ-EyeZ;
            const double Dot=A*(HitX-EyeX)+B*(HitY-EyeY)-C*EyeZ;
            return Dot*Dot/(A*A+B*B+C*C);
        };
        if(Centre(X,Y,.057)<=Centre((File(Stone)-4)*Spacing,(Rank(Stone)-4.5)*Spacing,1.74))
            return false;
        return Game.B.Find(Game.Selected,Square).Ok();
    }
}
