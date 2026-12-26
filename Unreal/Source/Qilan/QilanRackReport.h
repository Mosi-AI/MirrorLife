#pragma once
#include "QilanGalleyModel.h"
#include <algorithm>
#include <vector>

// Evidence of spray reaching the same load is independent for the two
// drawers. A timer finishing, drying, or a previous run cannot earn credit.
namespace QRack
{
struct Report
{
    std::vector<int> Treated;
    bool Done=false;
    void Reset(){Treated.clear();Done=false;}
    void StartFrame(const QKitchen::FState& A)
    {
        using S=QKitchen::EStage;
        const bool Ready=A.Phase==S::Ready;
        if(!A.On() || A.CancelDrain || A.Phase==S::Idle || A.Phase==S::Delay ||
           (A.Phase==S::Armed && !A.ArmedResume) || (A.Phase==S::Fill && !A.Servings) ||
           (Done && !Ready))Reset();
        Done=Ready && A.On() && !A.CancelDrain;
    }
    void Remove(int I)
    {
        Treated.erase(std::remove(Treated.begin(),Treated.end(),I),Treated.end());
    }
    void Spray(int I)
    {
        if(std::find(Treated.begin(),Treated.end(),I)==Treated.end())Treated.push_back(I);
    }
    int Result(int I,double Clean)const
    {
        if(!Done || std::find(Treated.begin(),Treated.end(),I)==Treated.end())return -1;
        return int(QKitchen::Limit(Clean*100.+.000001,0.,100.));
    }
};
} // namespace QRack
