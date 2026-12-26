#include "QilanScore.h"
#include "QilanPianist.h"
#include "QilanScoreCrown.h"
#include "QilanScoreTension.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "InputCoreTypes.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "QilanScoreListener.h"
#include "QilanPortalMotion.h"
#include "QilanPortal.h"
QScore::FAcoustics FQilanScore::Acoustics()const
{
    const auto& Pawn=Owner;
    double Recital=0.,Prelude=0.;
    for(const auto& Leaf:Pawn.Sliders)
    {
        if(Leaf.Name==TEXT("PocketRecital"))Recital=QPortal::Ease(Leaf.Alpha);
        else if(Leaf.Name==TEXT("PocketPrelude"))Prelude=QPortal::Ease(Leaf.Alpha);
    }
    const FVector Eye=Pawn.GetActorLocation()*.01;
    const FRotator Face=Pawn.GetActorRotation();
    const double Heading=FMath::DegreesToRadians(Face.Yaw);
    return QScore::HallMix(Eye.X,Eye.Y,Eye.Z,FMath::Cos(Heading),FMath::Sin(Heading),Recital,Prelude);
}
// Rearward energy for each real radiator, including the two cabinets.
// The mouth of an open door takes over as the apparent emitter outside.
static int QilanRearShade(const AQilanPawn& Pawn,int I)
{
    const auto& S=QScore::SeatDetail::Emitters[I];
    const FVector Eye=Pawn.GetActorLocation()*.01;
    const double Az=FMath::DegreesToRadians(Pawn.GetActorRotation().Yaw);
    const double X=S.X-Eye.X,Y=S.Y-Eye.Y,Z=S.Z-Eye.Z;
    const double Facing=(X*FMath::Cos(Az)+Y*FMath::Sin(Az))/FMath::Sqrt(X*X+Y*Y+Z*Z+S.RadiusSquared);
    const double Amount=FMath::Clamp(-Facing,0.,1.);
    return FMath::RoundToInt(1000.*Amount*Amount);
}
#include "QilanScoreSound.inl"

namespace QMusic
{
using Obj=TSharedPtr<FJsonObject>;
static FVector Triplet(const Obj& R,const TCHAR* Name,double Scale=1.)
{
    const auto& A=R->GetArrayField(Name);
    if(A.Num()!=3)return FVector::ZeroVector;
    return FVector(A[0]->AsNumber(),A[1]->AsNumber(),A[2]->AsNumber())*Scale;
}
static QScore::V3 ToMetres(const FVector& P){return {P.X,P.Y,P.Z};}
static int DeskOf(const FString& Id)
{
    static const TCHAR* const Names[]={TEXT("piano"),TEXT("drums"),TEXT("guitar"),TEXT("violin"),TEXT("xylo"),TEXT("zheng"),TEXT("bass")};
    for(int I=0;I<QScore::Desks;++I)if(Id==Names[I])return I;
    return -1;
}
static bool ReadRole(const FString& S,QScore::Role& Out)
{
    static const TCHAR* const R[]={TEXT("key"),TEXT("bar"),TEXT("pedal"),TEXT("string"),TEXT("drum"),TEXT("cymbal"),TEXT("hat"),TEXT("kick")};
    for(int I=0;I<8;++I)if(S==R[I]){Out=static_cast<QScore::Role>(I);return true;}
    return false;
}
static FQuat Facing(const FVector& X,const FVector& N)
{
    return FRotationMatrix::MakeFromXZ(X,N).ToQuat().GetNormalized();
}
}

// Rest-space, in millimetres. These four physical skins are flat and
// translate axially. The measured kit and two-hand sweeps constrain each
// azimuth. Other instruments, cymbals, pedals and the side-stick keep their
// authored contact. A point on the hoop must not drag a stick through it.
namespace QMusic
{
struct FDrumShift
{
    double X=0.,Y=0.,Yaw=0.;
};
static FDrumShift DrumShift(int Slot,double X,double Y,double Radius,const FVector& Axis,
    const FVector& Normal,const FVector& Grip,double Rise)
{
    if(Slot<1||Slot>4||!std::isfinite(X+Y+Radius+Rise))return {};
    struct FGuard
    {
        double R,Ax,Ay,Az,Nx,Ny,Nz,Follow;
        unsigned short Limit[128]; // 0.1 mm, positive rotation about +Z
    };
    static constexpr FGuard Safe[4]={
        { 171.800000000, -0.602813032, 0.794821322, -0.069824880, 0.069077600, 0.139173155, 0.987855818, 0.250000000,
            {
                1178, 1178, 1179, 1160, 1160, 1166, 1151, 1151, 1161, 1153, 1153, 1165, 1166, 1166, 1177, 1189,
                1189, 1202, 1218, 1223, 1243, 1266, 1266, 1290, 1321, 1321, 1371, 1380, 1411, 1441, 1444, 1494,
                1514, 1562, 1547, 1547, 1530, 1530, 1518, 1518, 1508, 1508, 1497, 1497, 1447, 1397, 1347, 1297,
                1272, 1272, 1299, 1349, 1399, 1449, 1499, 1502, 1511, 1511, 1524, 1524, 1538, 1538, 1553, 1545,
                1508, 1475, 1447, 1422, 1403, 1386, 1374, 1364, 1358, 1356, 1356, 1306, 1256, 1206, 1156, 1106,
                1056, 1012, 974, 941, 912, 887, 865, 847, 831, 817, 806, 797, 791, 786, 783, 782,
                782, 782, 783, 786, 791, 797, 806, 817, 831, 847, 865, 887, 912, 941, 974, 1012,
                1056, 1106, 1156, 1167, 1167, 1163, 1154, 1154, 1160, 1151, 1151, 1163, 1160, 1160, 1172, 1178
            } },
        { 121.000000000, -0.011085242, 0.965801339, -0.259046118, 0.100966743, 0.258819111, 0.960634366, 0.250000000,
            {
                681, 681, 665, 665, 668, 673, 659, 659, 667, 667, 664, 664, 682, 683, 683, 686,
                716, 712, 712, 734, 750, 750, 760, 771, 771, 798, 787, 778, 772, 772, 775, 775,
                775, 790, 791, 793, 825, 832, 841, 884, 898, 948, 998, 1009, 1009, 1005, 1005, 1003,
                1003, 1004, 1004, 1007, 1007, 1011, 1011, 980, 945, 930, 917, 907, 900, 895, 892, 891,
                891, 891, 941, 991, 1041, 1032, 1032, 1023, 1023, 1014, 1014, 1009, 1009, 1006, 1006, 1003,
                1003, 1004, 1004, 1006, 1006, 1012, 1012, 1017, 1017, 1027, 1027, 1039, 1039, 1049, 1023, 1009,
                959, 959, 946, 896, 896, 848, 838, 835, 785, 783, 783, 750, 738, 738, 727, 702,
                702, 711, 684, 675, 675, 681, 664, 663, 663, 669, 660, 660, 662, 672, 670, 670
            } },
        { 146.400000000, 0.005196142, 0.965779173, -0.259313689, -0.084185978, 0.258819088, 0.962250176, 0.000000000,
            {
                933, 921, 921, 924, 909, 909, 913, 910, 908, 908, 928, 918, 918, 936, 939, 939,
                951, 971, 971, 975, 1013, 1013, 1015, 1065, 1065, 1083, 1122, 1122, 1172, 1185, 1185, 1199,
                1199, 1202, 1207, 1212, 1223, 1237, 1255, 1272, 1265, 1265, 1260, 1260, 1254, 1254, 1251, 1251,
                1248, 1248, 1250, 1250, 1255, 1255, 1262, 1262, 1221, 1189, 1173, 1161, 1151, 1144, 1140, 1138,
                1138, 1188, 1238, 1288, 1285, 1275, 1225, 1175, 1170, 1120, 1102, 1102, 1053, 1053, 1059, 1034,
                1034, 1056, 1044, 1044, 1085, 1085, 1090, 1140, 1148, 1198, 1236, 1283, 1299, 1299, 1311, 1277,
                1277, 1259, 1209, 1194, 1144, 1144, 1110, 1085, 1081, 1031, 1031, 1032, 986, 986, 988, 955,
                951, 951, 938, 924, 924, 928, 911, 911, 925, 910, 908, 908, 919, 916, 916, 933
            } },
        { 197.200000000, -0.992020669, -0.095986546, -0.081740900, -0.087036301, 0.052336039, 0.994829443, 0.750000000,
            {
                1094, 1095, 1099, 1106, 1117, 1133, 1152, 1177, 1206, 1242, 1285, 1335, 1385, 1412, 1412, 1441,
                1438, 1438, 1483, 1476, 1476, 1521, 1521, 1554, 1575, 1575, 1625, 1631, 1617, 1607, 1603, 1603,
                1653, 1703, 1753, 1779, 1765, 1765, 1748, 1748, 1738, 1738, 1729, 1729, 1723, 1723, 1720, 1720,
                1720, 1720, 1725, 1725, 1731, 1731, 1742, 1742, 1755, 1755, 1770, 1770, 1788, 1788, 1806, 1806,
                1825, 1810, 1810, 1791, 1774, 1774, 1758, 1758, 1744, 1744, 1734, 1730, 1680, 1630, 1580, 1530,
                1480, 1430, 1380, 1333, 1292, 1257, 1226, 1200, 1177, 1158, 1143, 1130, 1120, 1114, 1110, 1108,
                1108, 1108, 1110, 1114, 1120, 1130, 1143, 1158, 1177, 1200, 1226, 1257, 1292, 1333, 1380, 1430,
                1439, 1447, 1413, 1373, 1323, 1273, 1232, 1198, 1170, 1146, 1128, 1114, 1104, 1097, 1094, 1094
            } }
    };
    const auto& G=Safe[Slot-1];
    // A replacement rig needs its own measurement. Retain the central
    // stroke if its diameter, pose or fulcrum disagrees with this set.
    if(std::abs(Radius-G.R)>.01||std::abs(Rise-21.5)>.001||
        (Axis-FVector(G.Ax,G.Ay,G.Az)).SizeSquared()>1.e-9||
        (Normal-FVector(G.Nx,G.Ny,G.Nz)).SizeSquared()>1.e-9||
        (Grip-FVector(27.2474577,0.,8.6434007)).SizeSquared()>1.e-8)return {};
    const double Radial=std::sqrt(X*X+Y*Y);
    if(!(Radial>.0001&&Radial<=G.R+.02))return {};
    double Index=std::atan2(Y,X)*(128./6.2831853071795864769);
    if(Index<0.)Index+=128.;
    const int A=int(Index);
    const double F=Index-A;
    const double Available=.1*((1.-F)*G.Limit[A&127]+F*G.Limit[(A+1)&127]);
    const double Ratio=Radial>Available?Available/Radial:1.;
    const double Side=Y*Ratio;
    return {X*Ratio,Side,-std::asin(G.Follow*Side/272.474577)};
}
}

// F50 rosewood bars. The played position controls tonal colour. Only the
// visible mallet is limited by the swept tool, frame and two-hand geometry.
// The manual and physical strike paths retain their own velocity models.
namespace QMusic
{
struct FBarPoint
{
    double X=0.,Y=0.,Cos=0.,Sin=0.;
    bool Valid=false;
};
static FBarPoint LocateBar(const QScore::Region& R,const QScore::V3& At)
{
    if(R.id!=QScore::Bars||R.role!=QScore::Role::Bar||R.round||R.slot<0||R.slot>=44||
       !(R.dims.x>1.e-5&&R.dims.y>1.e-5&&R.dims.z>1.e-5)||
       !std::isfinite(R.dims.x+R.dims.y+R.dims.z+R.yaw))return {};
    const double A=R.yaw*.01745329251994329577,C=std::cos(A),S=std::sin(A);
    const double X=1000.*(At.x-R.center.x),Y=1000.*(At.y-R.center.y),Z=1000.*(At.z-R.center.z);
    const double U=C*X+S*Y,V=C*Y-S*X;
    // Physical side walls extend beyond the playable top. Reject missing
    // or grossly displaced manifold points instead of calling them edges.
    if(!std::isfinite(U+V+Z)||std::abs(U)>500.*R.dims.x+5.||
       std::abs(V)>500.*R.dims.y+5.||std::abs(Z)>500.*R.dims.z+20.)return {};
    return {U,V,C,S,true};
}
static int BarTint(const QScore::Region& R,const QScore::V3& At)
{
    const auto P=LocateBar(R,At);
    if(!P.Valid)return 7;
    // Same rectangular reach and rounding as PickDetail::Box and Point.
    const double U=std::abs(P.X)/(500.*R.dims.x),V=std::abs(P.Y)/(500.*R.dims.y);
    const double K=U>V?U:V;
    return int(std::floor(((K>1.?1.:K)-.414)*123.+.5));
}
struct FBarAim
{
    QScore::V3 Metres{};
    double Turn=0.;
};
static FBarAim BarOffset(const QScore::Region& R,const QScore::V3& At,const QScore::V3& Rest,
    const QScore::V3& Axis,const QScore::V3& Normal,const QScore::V3& Grip,double Angle)
{
    const auto P=LocateBar(R,At);
    if(!P.Valid)return {};
    struct FBarLimit
    {
        double East,South,Top,Length,Ax,Ay;
        double MinusX,PlusX,FarLimit,NearLimit,Fan;
    };
    // Centre (m), top (m), full selector length (mm), hand axis, and four
    // travel limits in the bar frame (mm), then outward yaw at 52 mm.
    // Re-authored bar, tool and pivot dimensions require a new clearance test.
    static constexpr FBarLimit Checked[]={
        {36.55405854,17.63596956,-6.140000209,363.20, 0.602394070, 0.798198838,  14,  14,  97, 112,   0},
        {36.64623120,17.31247418,-6.098000030,358.76, 0.301968095, 0.953318032,  14,  14, 112, 112,   0},
        {36.59894502,17.64508109,-6.140000209,354.32, 0.555111085, 0.831776222,  14,  14,  96, 112,   0},
        {36.68961240,17.32866750,-6.098000030,349.88, 0.256944890, 0.966426057,  14,  14, 112, 112,   0},
        {36.64383150,17.65419263,-6.140000209,345.44, 0.499340769, 0.866405677,  14,  14,  96, 112,   0},
        {36.73299361,17.34486082,-6.098000030,341.00, 0.208090113, 0.978109659,  14,  14, 112, 112,   0},
        {36.68871799,17.66330416,-6.140000209,336.56, 0.433693134, 0.901060634,  14,  14,  95, 112,   0},
        {36.73360447,17.67241569,-6.140000209,327.68, 0.356888987, 0.934146804,  14,  14,  95, 112,   6},
        {36.81975601,17.37724746,-6.098000030,323.24, 0.098674965, 0.995119717,  14,  14, 112, 112,   0},
        {36.77849096,17.68152723,-6.140000209,318.80, 0.268063698, 0.963401190,  14,  14,  94, 112,   8},
        {36.86313722,17.39344079,-6.098000030,314.36, 0.038320324, 0.999265507,  14,  14, 112, 112,   0},
        {36.82337744,17.69063876,-6.140000209,309.92, 0.167205939, 0.985921992,  14,  14,  94, 112,  12},
        {36.86826393,17.69975029,-6.140000209,301.04, 0.055651966, 0.998450228,  14,  14,  94, 112,  16},
        {36.94989962,17.42582743,-6.098000030,296.60,-0.091907594, 0.995767540,  14,  14, 112, 112,   0},
        {36.91315041,17.70886183,-6.140000209,292.16,-0.063571923, 0.997977260,  14,  14,  93, 112,  20},
        {36.99328083,17.44202075,-6.098000030,287.72,-0.160485024, 0.987038275,  14,  14, 112, 112,   0},
        {36.95803689,17.71797336,-6.140000209,283.28,-0.185849787, 0.982578168,  14,  14,  93, 112,  22},
        {37.03666203,17.45821407,-6.098000030,278.84,-0.230193209, 0.973144946,  14,  14, 112, 112,   0},
        {37.00292338,17.72708489,-6.140000209,274.40,-0.305690274, 0.952131008,  14,  14,  92, 111,  21},
        {37.04780986,17.73619642,-6.140000209,265.52,-0.417872985, 0.908505458,  14,  14,  92, 107,  19},
        {37.12342444,17.49060072,-6.098000030,261.08,-0.368691929, 0.929551645,  14,  14, 112, 105,   0},
        {37.09269635,17.74530796,-6.140000209,256.64,-0.518518376, 0.855066485,  14,3.75,  91, 102,  16},
        {37.16680564,17.50679404,-6.098000030,252.20,-0.435259113, 0.900305229,  14,  12, 112, 101,   9},
        {37.13758283,17.75441949,-6.140000209,247.76, 0.125553387, 0.992086865,3.75,  14,  91,  98, -16},
        {37.18246931,17.76353102,-6.140000209,238.88, 0.011494847, 0.999933932,  14,  14,  91,  93, -17},
        {37.25356805,17.53918068,-6.098000030,234.44,-0.109731060, 0.993961314,  14,  14, 109,  92,   0},
        {37.22735580,17.77264256,-6.140000209,230.00,-0.108569884, 0.994088819,  14,  14,  90,  89, -17},
        {37.29694925,17.55537401,-6.098000030,225.56,-0.183987283, 0.982928624,  14,  14, 105,  88,   0},
        {37.27224228,17.78175409,-6.140000209,221.12,-0.229695120, 0.973262632,  14,  14,  87,  84, -17},
        {37.34033046,17.57156733,-6.098000030,216.68,-0.259148606, 0.965837461,  14,  14, 100,  83,   0},
        {37.31712877,17.79086562,-6.140000209,212.24,-0.346468289, 0.938061685,  14,  14,  87,  80, -17},
        {37.36201525,17.79997716,-6.140000209,203.36,-0.454153028, 0.890923693,  14,  14,  82,  76, -14},
        {37.42709286,17.60395397,-6.098000030,198.92,-0.406704017, 0.913559983,  14,  14,  91,  74,   0},
        {37.40690174,17.80908869,-6.140000209,194.48,-0.549569501, 0.835448002,  14,  14,  79,  71,  -9},
        {37.47047407,17.62014729,-6.098000030,190.04,-0.476393095, 0.879232403,  14,  14,  87,  70,   0},
        {37.45178822,17.81820022,-6.140000209,185.60,-0.631369557, 0.775482097,  14,  14,  79,  68,   0},
        {37.49667470,17.82731176,-6.140000209,176.72,-0.699754083, 0.714383807,  14,  14,  74,  63,   0},
        {37.55723647,17.65253394,-6.098000030,172.28,-0.602161026, 0.798374661,  14,  14,  78,  61,   0},
        {37.54156119,17.83642329,-6.140000209,167.84,-0.755925250, 0.654657938,  14,  14,  72,  59,   0},
        {37.60061768,17.66872726,-6.098000030,163.40,-0.656923320, 0.753957394,  14,  14,  74,  57,   0},
        {37.58644767,17.84553482,-6.140000209,158.96,-0.801553269, 0.597923370,  14,  14,  69,  54,   0},
        {37.64399888,17.68492058,-6.098000030,154.52,-0.705913150, 0.708298401,  14,  14,  69,  52,   0},
        {37.63133416,17.85464636,-6.140000209,150.08,-0.838394428, 0.545064017,  14,  14,  67,  50,   0},
        {37.67622064,17.86375789,-6.140000209,141.20,-0.868074407, 0.496434109,  14,  14,  62,  46,   0},
    };
    const auto& B=Checked[R.slot];
    const auto Near=[](double A,double Expected){return std::abs(A-Expected)<1.e-6;};
    if(!Near(R.dims.x,.0392)||!Near(R.dims.y,B.Length*.001)||!Near(R.dims.z,.00966)||
       !Near(R.yaw,12.)||!Near(Angle,20.5)||!Near(R.center.x,B.East)||!Near(R.center.y,B.South)||
       !Near(R.center.z,B.Top-.00445)||!Near(Rest.x,B.East)||!Near(Rest.y,B.South)||!Near(Rest.z,B.Top)||
       !Near(Axis.x,B.Ax)||!Near(Axis.y,B.Ay)||!Near(Axis.z,0.)||
       !Near(Normal.x,0.)||!Near(Normal.y,0.)||!Near(Normal.z,1.)||
       !Near(Grip.x,.244215535)||!Near(Grip.y,0.)||!Near(Grip.z,.06286499))return {};
    const double X=P.X<-B.MinusX?-B.MinusX:(P.X>B.PlusX?B.PlusX:P.X);
    const double Y=P.Y<-B.FarLimit?-B.FarLimit:(P.Y>B.NearLimit?B.NearLimit:P.Y);
    // Near-edge strokes fan the handles away from the torso. The pivot
    // and full rebound arc rotate together about the tip, preserving contact.
    const double Turn=(Y>0.?(Y<52.?Y/52.:1.):0.)*B.Fan*.01745329251994329577;
    return {{.001*(P.Cos*X-P.Sin*Y),.001*(P.Sin*X+P.Cos*Y),0.},Turn};
}
}
#include "QilanScoreBow.inl"
#include "QilanScorePiece.inl"
#include "QilanScoreImpact.inl"

FQilanScore::FQilanScore(AQilanPawn& Resident):Owner(Resident){}
FQilanScore::~FQilanScore()=default;
bool FQilanScore::Load(const QMusic::Obj& Site)
{
    using namespace QMusic;
    if(!Site->HasField(TEXT("music")))return true;
    const auto& Hall=Site->GetObjectField(TEXT("music"));
    if(Hall->GetIntegerField(TEXT("version"))!=1||Hall->GetNumberField(TEXT("reference"))!=440.)return false;
    const auto& Desks=Hall->GetArrayField(TEXT("instruments"));
    if(Desks.Num()!=QScore::Desks)return false;
    for(int Id=0;Id<QScore::Desks;++Id)
    {
        const auto& D=Desks[Id]->AsObject();
        if(DeskOf(D->GetStringField(TEXT("id")))!=Id||D->GetIntegerField(TEXT("index"))!=Id)return false;
        if(Id==QScore::Piano)
            PianoAnchor=FTransform(FRotator(0.,D->GetNumberField(TEXT("yaw"))-90.,0.),Triplet(D,TEXT("origin"),100.));
        Marks[Id]=TEXT("Play")+D->GetStringField(TEXT("tag"));
        Expected+=D->GetIntegerField(TEXT("parts"));
        for(const auto& J:D->GetArrayField(TEXT("views")))
        {
            const auto& V=J->AsObject();
            FAngle& C=Views[Id].AddDefaulted_GetRef();
            C.Name=V->GetStringField(TEXT("name"));
            C.Eye=Triplet(V,TEXT("eye"),100.);
            C.Aim=(Triplet(V,TEXT("aim"),100.)-C.Eye).Rotation();
            C.Fov=float(V->GetNumberField(TEXT("fov")));
            C.Touchable=C.Name==TEXT("Play")||C.Name==TEXT("Neck")||C.Name==TEXT("Pedal")||C.Name==TEXT("Pedals")||C.Name==TEXT("Bow");
            if(C.Fov<24||C.Fov>119||C.Eye.ContainsNaN()||C.Aim.ContainsNaN())return false;
        }
        if(Views[Id].IsEmpty()||Views[Id][0].Name!=TEXT("Play"))return false;
        const auto& Slots=D->GetArrayField(TEXT("keys"));
        if(Slots.Num()!=QScore::Keys[Id])return false;
        for(int Slot=0;Slot<Slots.Num();++Slot)
        {
            const auto& K=Slots[Slot]->AsObject();
            if(K->GetIntegerField(TEXT("note"))!=QScore::OpenNote(Id,Slot)||K->GetIntegerField(TEXT("slot"))!=Slot)return false;
            const auto& Hits=K->GetArrayField(TEXT("hits"));
            if(Hits.IsEmpty())return false;
            for(const auto& J:Hits)
            {
                const auto& H=J->AsObject();
                QScore::Region& T=Targets.AddDefaulted_GetRef();T.id=Id;T.slot=Slot;
                if(!ReadRole(K->GetStringField(TEXT("role")),T.role))return false;
                if(T.role==QScore::Role::String)
                {
                    T.start=ToMetres(Triplet(H,TEXT("start")));T.end=ToMetres(Triplet(H,TEXT("end")));
                    T.hasLeft=H->HasField(TEXT("left"));
                    if(T.hasLeft)T.left=ToMetres(Triplet(H,TEXT("left")));
                    T.radius=H->GetNumberField(TEXT("radius"));
                    if(T.radius<=0.||T.radius>=.09)return false;
                }
                else
                {
                    T.center=ToMetres(Triplet(H,TEXT("center")));T.dims=ToMetres(Triplet(H,TEXT("dims")));
                    T.yaw=H->GetNumberField(TEXT("yaw"));T.round=H->GetBoolField(TEXT("round"));
                    if(H->HasField(TEXT("normal")))T.normal=ToMetres(Triplet(H,TEXT("normal")));
                }
            }
        }
    }
    Enabled=true;
    return true;
}
bool FQilanScore::Add(const QMusic::Obj& Data,UStaticMeshComponent* Comp,const FTransform& Rest)
{
    if(!Enabled||!Comp)return false;
    Comp->SetAffectDistanceFieldLighting(false);
    if(!Data->HasField(TEXT("musicBody")))return false;
    const auto& ContactShape=Data->GetObjectField(TEXT("musicBody"));
    const bool IsBow=Data->HasField(TEXT("musicBow"));
    if(IsBow||Data->HasField(TEXT("musicStick")))
    {
        const auto& Spec=Data->GetObjectField(IsBow?TEXT("musicBow"):TEXT("musicStick"));
        return ReadTools(Spec,Comp,IsBow)&&FitBody(ContactShape,Comp,true);
    }
    const auto& C=Data->GetObjectField(TEXT("musicPart"));
    auto& M=Members.AddDefaulted_GetRef();M.Mesh=Comp;M.Rest=Rest;
    M.Group=Data->GetStringField(TEXT("name"));
    M.Desk=QMusic::DeskOf(C->GetStringField(TEXT("id")));
    M.Slot=C->GetIntegerField(TEXT("slot"));
    M.Axis=QMusic::Triplet(C,TEXT("axis")).GetSafeNormal();
    M.Angle=float(FMath::DegreesToRadians(C->GetNumberField(TEXT("degrees"))));
    M.Travel=QMusic::Triplet(C,TEXT("travel"),100.);
    M.IsBend=C->GetStringField(TEXT("action"))==TEXT("bend");
    return QScore::Valid(M.Desk,M.Slot)&&M.Axis.IsNormalized()&&(!M.IsBend||M.Desk==QScore::Zither)&&FitBody(ContactShape,Comp,false);
}
bool FQilanScore::ReadTools(const QMusic::Obj& Spec,UStaticMeshComponent* Comp,bool Bow)
{
    auto& T=Tools.AddDefaulted_GetRef();
    T.Mesh=Comp;
    T.Bow=Bow;
    T.Id=Bow?QScore::Violin:Spec->GetIntegerField(TEXT("id"));
    T.Index=Bow?0:Spec->GetIntegerField(TEXT("hand"));
    if(!Bow)T.Pivot=Spec->HasField(TEXT("pivot"))?QMusic::Triplet(Spec,TEXT("pivot"),100.):FVector(Spec->GetNumberField(TEXT("grip"))*100.,0.,0.);
    auto Decode=[](const QMusic::Obj& Q,FPose& P){
        P.At=QMusic::Triplet(Q,TEXT("center"),100.);
        P.Axis=QMusic::Triplet(Q,TEXT("axis")).GetSafeNormal();
        P.Normal=QMusic::Triplet(Q,TEXT("normal")).GetSafeNormal();
        Q->TryGetStringField(TEXT("surface"),P.Group);
        Q->TryGetNumberField(TEXT("angle"),P.Angle);
        Q->TryGetNumberField(TEXT("stroke"),P.Stroke);P.Stroke*=100.;
        return P.Axis.IsNormalized()&&P.Normal.IsNormalized()&&FMath::Abs(FVector::DotProduct(P.Normal,P.Axis))<.001;
    };
    for(const auto& J:Spec->GetArrayField(TEXT("poses")))
    {
        const auto& Item=J->AsObject();
        FPose& Pose=T.Poses.AddDefaulted_GetRef();
        Pose.Slot=Bow?T.Poses.Num()-1:Item->GetIntegerField(TEXT("slot"));
        if(!QScore::Valid(T.Id,Pose.Slot)||!Decode(Item,Pose))return false;
    }
    if(Bow)
    {
        if(!Decode(Spec->GetObjectField(TEXT("home")),T.Rest)||T.Poses.Num()!=4)return false;
        Comp->SetRelativeTransform(FTransform(QMusic::Facing(T.Rest.Axis,T.Rest.Normal),T.Rest.At));
        T.Shown=true;
    }
    else Comp->SetVisibility(false);
    return !T.Poses.IsEmpty();
}
bool FQilanScore::Setup()
{
    if(!Enabled)return true;
    if(Expected!=Members.Num()||Expected!=Contacts.Num())return false;
    UE_LOG(LogTemp,Display,TEXT("QILAN_SCORE_FIT moving=%d tools=%d convex=%d"),Contacts.Num(),Tools.Num(),CellCount);
    for(int I=0;I<QScore::Desks;++I)
        if(!Owner.Stations.ContainsByPredicate([this,I](const auto& S){return S.Name==Marks[I];}))return false;
    for(auto& Tool:Tools)for(auto& Aim:Tool.Poses)
    {
        if(Aim.Group.IsEmpty())continue;
        Aim.Surface=Members.IndexOfByPredicate([&Aim](const FMember& G){return G.Group==Aim.Group;});
        if(Aim.Surface==INDEX_NONE)return false;
    }
    UE_LOG(LogTemp,Display,TEXT("QILAN_SCORE members=%d targets=%d tools=%d hz=440"),Members.Num(),Targets.Num(),Tools.Num());
    const TCHAR* Cmd=FCommandLine::Get();
    AutoPiano=!FParse::Param(Cmd,TEXT("QScoreProbe"))&&!FCString::Stristr(Cmd,TEXT("QCanonFilm="))&&!FParse::Param(Cmd,TEXT("QNoPianist"));
    if(AutoPiano)
    {
        Pianist=MakeUnique<FQilanPianist>();
        if(!Pianist->Load(Owner.Site.Get(),PianoAnchor,QProgramme::CanonEnd))
        {
            UE_LOG(LogTemp,Display,TEXT("QILAN_QIXUE optional model unavailable, continuing with instrument"));
            Pianist.Reset();
        }
        for(auto& Station:Owner.Stations)
        {
            // Recital is the resident bookmark. Play() still uses the original
            // seated desk view, calibrated to touchscreen and mouse targets.
            const bool Recital=Station.Name==TEXT("Recital");
            if(!Recital&&(!Pianist||Station.Name!=Marks[QScore::Piano]))continue;
            Station.Eye=PianoAnchor.TransformPosition(Recital?FVector(15.8,195.4,122.8):FVector(-67.,-98.,141.));
            const FVector Toward=PianoAnchor.TransformPosition(Pianist?(Recital?FVector(-17.,1.2,96.1):FVector(-24.,0.,100.3)):FVector(5.,0.,80.))-Station.Eye;
            Station.Aim=Toward.Rotation();
            Station.FocusCm=float(Toward.Size());
            Station.Fov=Recital?48.2f:66.f;
            if(Recital)Station.FStop=4.f;
            Station.FreeLens=true;
            Station.Walk.X=Station.Eye.X;
            Station.Walk.Y=Station.Eye.Y;
        }
    }
    RefreshLine();
    return true;
}
bool FQilanScore::InRoom()const
{
    if(!Enabled)return false;
    const FVector P=Owner.GetActorLocation();
    return P.X>3544.&&P.X<4281.&&P.Y>935.&&P.Y<2307.&&P.Z>-709.&&P.Z< -279.;
}
int FQilanScore::AtMark()const
{
    if(!InRoom()||!Owner.Stations.IsValidIndex(Owner.Station))return -1;
    const auto& S=Owner.Stations[Owner.Station];
    if(AutoPiano&&S.Name==TEXT("Recital")&&FVector::DistSquared(S.Eye,Owner.GetActorLocation())<95.*95.)return QScore::Piano;
    for(int I=0;I<QScore::Desks;++I)
        if(Marks[I]==S.Name&&FVector::DistSquared(S.Eye,Owner.GetActorLocation())<225.*225.)return I;
    return -1;
}
int FQilanScore::WithinReach()const
{
    if(!CanPlay())return -1;
    const int Known=AtMark();
    if(Known>=0)return Known;
    const FVector Eye=Owner.GetActorLocation();
    double Radius=164.;
    int Best=INDEX_NONE;
    for(int Id=0;Id<QScore::Desks;++Id)
    {
        const FVector To=Views[Id][0].Eye-Eye;
        const double Dist=To.Size2D();
        if(Dist>Radius||FMath::Abs(To.Z)>125.)continue;
        if(Dist>55.&&FVector::DotProduct(Owner.GetActorForwardVector(),To.GetSafeNormal2D())<.13)continue;
        Best=Id;Radius=Dist;
    }
    return Best;
}
bool FQilanScore::CanPlay()const
{
    return InRoom()&&Owner.QueuedStation<0&&!Owner.bSeated&&Owner.Leap<=0.&&!(Owner.Hands&&Owner.Hands->Busy());
}
bool FQilanScore::Play(int Id,int View)
{
    if(Id<0||Id>=QScore::Desks||!Views[Id].IsValidIndex(View)||!CanPlay())return false;
    if((Demonstrating()&&!Accompanying)||(Desk<0&&WithinReach()!=Id))return false;
    if(Desk<0)
    {
        if(Accompanying||ActiveContacts>0)Flush();else ResetContacts();
        SavedEye=Owner.GetActorLocation();SavedAim=Owner.GetActorRotation();
        SavedFly=Owner.bFly;SavedFov=Owner.LensTarget;
    }
    if(Desk>=0&&Desk!=Id)return false;
    for(int K=0;K<12;++K)Raise(K);
    Desk=Id;Angle=View;
    auto& C=Views[Id][View];
    Owner.SetActorLocationAndRotation(C.Eye,C.Aim);
    Owner.bFly=true;
    Owner.VelocityInput=Owner.RemoteMotion=FVector::ZeroVector;
    Owner.PendingLook=FVector2D::ZeroVector;
    Owner.LensTarget=C.Fov;
    Owner.Lens->SetFieldOfView(C.Fov);
    if(auto* Controller=Cast<APlayerController>(Owner.GetController());Controller&&Controller->PlayerCameraManager)
        Controller->PlayerCameraManager->SetGameCameraCutThisFrame();
    Owner.NextSignal=0.f;
    return true;
}
void FQilanScore::Flush()
{
    PieceMs=-1;IndexInPiece=0;CanonActive=false;Accompanying=false;ResetContacts();
    Concert.Reset([this](const QScore::FMessage& M){Notice(M);});
    for(auto& F:Touch)F=FTip{};
    for(auto& F:Physical)F=FTip{};
    NativeMouse=false;
    LastCurve=-1;
    RestTime=1.2;
    Owner.NextSignal=0.f;
}
void FQilanScore::Leave()
{
    if(Demonstrating())Flush();
    if(!Playing())return;
    Flush();
    Desk=Angle=-1;
    ResumesAt=double(Owner.GetWorld()->GetTimeSeconds())+.7;
    Owner.SetActorLocationAndRotation(SavedEye,SavedAim);
    Owner.bFly=SavedFly;
    Owner.LensTarget=SavedFov;
    Owner.Lens->SetFieldOfView(SavedFov);
    NativeEnabled=false;
    KeyShift=0;
}
void FQilanScore::Post(int Code,int Id,int Slot,int V,int Offset,int Tint)
{
    const unsigned int N=++Serial;
    Echos[N%24u]=FEcho{Code,Id,Slot,V,Offset,Tint,N};
    Owner.NextSignal=0.f;
}
void FQilanScore::RefreshLine()
{
    const bool Line=Owner.MEP.RecitalLive();
    if(Line!=Concert.Line)
    {
        Concert.Power(Line,Concert.Amp[0],Concert.Amp[1],[this](const auto& E){Notice(E);});
        Owner.NextSignal=0.f;
    }
}
bool FQilanScore::Perform(int Code,int Id,int Slot,int Velocity,int Cents,int Color,bool Relay)
{
    if(!QScore::Valid(Id,Slot))return false;
    if((Code==0||Code==2)&&(Id!=Desk||Blocked(Id,Slot)))return false;
    RefreshLine();
    auto Sink=[this](const auto& Event){Notice(Event);};
    const bool Ok=Code==0?Concert.Down(Id,Slot,Velocity,Cents,Color,Sink):
        Code==1?Concert.Up(Id,Slot,Sink):Code==2?Concert.Press(Id,Slot,Cents,Sink):
        Code==3?Concert.Stop(Id,Slot,Sink):false;
    if(Ok&&Relay)Post(Code,Id,Slot,Velocity,Cents,Color);
    if(Ok)Owner.NextSignal=0.f;
    return Ok;
}
void FQilanScore::Notice(const QScore::FMessage& E)
{
    using QScore::ETouch;
    RestTime=3.;
    if(E.Op==ETouch::Strike)
    {
        Mechanics.Strike(E.Id,E.Slot,E.Force/127.f);
        // An object that hit the instrument is already the striker.
        if(!Playing()&&!Demonstrating())return;
        for(auto& Tool:Tools)
        {
            if(Tool.Id!=E.Id)continue;
            const int Selected=Tool.Poses.IndexOfByPredicate([&E](const FPose& P){return P.Slot==E.Slot;});
            if(Selected<0)continue;
            Tool.Selected=Selected;Tool.Elapsed=0.;Tool.Strength=E.Force/127.;Tool.Holding=true;
            Tool.SkinShift=FVector::ZeroVector;Tool.SkinTurn=0.;
        }
    }
    else if(E.Op==ETouch::Lift)
    {
        Mechanics.Lift(E.Id,E.Slot);
        for(auto& Tool:Tools)
        {
            if(Tool.Id==E.Id&&Tool.Bow&&Tool.Selected>=0&&Tool.Poses[Tool.Selected].Slot==E.Slot)
            {
                // Bow poses are indexed in string order by ReadTools.
                const int k=Concert.ActiveBow();
                Tool.Holding=k>=0;Tool.Elapsed=0.;
                if(Tool.Holding){Tool.Selected=k;Tool.Strength=Concert.BowForce[k]/127.;}
            }
        }
    }
    else if(E.Op==ETouch::Bend)
    {
        // Either half has the same absolute full angle. Read it only at input changes.
        const auto* Segment=Members.FindByPredicate([&E](const FMember& Part){
            return Part.IsBend&&Part.Desk==E.Id&&Part.Slot==E.Slot;
        });
        const float TravelRad=Segment?Segment->Angle:0.f;
        Mechanics.Bend(E.Id,E.Slot,QScore::ZhengTension::Goal(E.Cents,TravelRad));
    }
    else
    {
        if(E.Op==ETouch::Clear)
        {
            Mechanics.Reset();
            for(auto& T:Tools)
            {
                T.Holding=false;T.Selected=-1;
                T.SkinShift=FVector::ZeroVector;T.SkinTurn=0.;
                if(!T.Bow){T.Mesh->SetVisibility(false);T.Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);T.Shown=false;}
            }
        }
        if(E.Op==ETouch::Note&&QScore::Amplified(E.Id))
        {
            const double V=E.Force/127.;
            AmpLevel[E.Id==QScore::Bass?1:0]=V*V;
        }
        if(!Owner.bStreaming)Sound(E);
    }
}
void FQilanScore::Stick(FHand& T,double Dt)
{
    if(T.Bow)
    {
        const int Preview=Demonstrating()&&!CanonActive&&!T.Holding
            ? QMusic::UpcomingBow(QProgramme::Events,IndexInPiece,PieceMs) : -1;
        QMusic::DriveViolinBow(T,Desk==QScore::Violin||(Demonstrating()&&!CanonActive),Dt,Preview);
        return;
    }
    if(T.Selected<0)return;
    const FPose& P=T.Poses[T.Selected];
    auto Interp=[](double V){const double K=FMath::Clamp(V,0.,1.);return K*K*(3.-2.*K);};
    const double Before=T.Elapsed;
    T.Elapsed+=Dt;
    const double Window=.207-.051*T.Strength;
    if(Before>Window)
    {
        if(T.Shown){T.Mesh->SetVisibility(false);T.Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);T.Shown=false;}
        T.Selected=-1;
        return;
    }
    // A stroke begins at impact. Never show an extra preparatory stroke
    // after the corresponding sound has begun, even at low frame rates.
    if(!T.Shown){T.Mesh->SetVisibility(true);T.Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);T.Shown=true;}
    const double U=Before<=.00001?0.:FMath::Min(1.,T.Elapsed/Window);
    const double Rise=(.56+.44*T.Strength)*Interp(U*1.41);
    FQuat F=QMusic::Facing(P.Axis,P.Normal);
    FVector Point=P.At;
    if(T.Id==QScore::Kit||T.Id==QScore::Bars)
    {
        Point+=T.SkinShift;
        if(T.SkinTurn!=0.)F=F*FQuat(FVector::UpVector,T.SkinTurn);
    }
    if(P.Surface>=0)
    {
        const auto& M=Members[P.Surface];
        const auto Frame=M.Mesh->GetRelativeTransform();
        Point=Frame.TransformPosition(M.Rest.InverseTransformPosition(Point));
        F=Frame.GetRotation()*M.Rest.GetRotation().Inverse()*F;
    }
    const FQuat Rotate(FVector::RightVector,FMath::DegreesToRadians(P.Angle*Rise));
    T.Mesh->SetRelativeTransform(FTransform((F*Rotate).GetNormalized(),Point+F.RotateVector(T.Pivot-Rotate.RotateVector(T.Pivot))));
}
void FQilanScore::Animate(double Dt)
{
    // During the bundled performance StepPiece already advanced to PieceMs.
    if(!Demonstrating())Mechanics.Step(Dt);
    for(auto& M:Members)
    {
        const float Driven=float(Mechanics.Amount(M.Desk,M.Slot,M.IsBend));
        const float Value=M.Desk==QScore::Piano?FMath::Max(Driven,float(M.Bearing.Position)):Driven;
        if(Value==M.Previous||(Value!=0.f&&FMath::Abs(Value-M.Previous)<.0002f))continue;
        M.Previous=Value;
        FTransform Pose=M.Rest;
        Pose.SetRotation((FQuat(M.Axis,M.Angle*Value)*M.Rest.GetRotation()).GetNormalized());
        Pose.SetTranslation(M.Rest.GetTranslation()+M.Travel*Value);
        M.Mesh->SetRelativeTransform(Pose);
    }
    for(auto& Tool:Tools)Stick(Tool,Dt);
}
// The only multi-desk source is the bundled, bounded performance. It runs
// through the same fingering, dampers, strokes, electrical loads and sound
// callbacks as manual input. Client note commands remain local to one desk.
bool FQilanScore::StartPiece(bool PlayCanon,bool Automatic)
{
    if(!Enabled||Playing()||(Demonstrating()&&!Accompanying)||!Obstructions.IsEmpty())return false;
    if(!Automatic&&(!InRoom()||Owner.QueuedStation>=0||Owner.Leap>0.||(Owner.Hands&&Owner.Hands->Busy())))return false;
    Flush();
    RefreshLine();
    ++Take;
    CanonActive=PlayCanon;
    Accompanying=Automatic;
    PieceOrigin=double(Owner.GetWorld()->GetTimeSeconds());
    PieceMs=0;Owner.NextSignal=0.f;
    if(Automatic)UE_LOG(LogTemp,Display,TEXT("QILAN_QIXUE Canon1919 take=%u duration=%d model=%d streaming=%d"),Take,PieceLength(),int(Pianist.IsValid()),int(Owner.bStreaming));
    return true;
}
int FQilanScore::PieceLength()const
{
    return CanonActive?QProgramme::CanonEnd:QProgramme::Length;
}
bool FQilanScore::StepPiece(int TimeMs)
{
    if(!Demonstrating()||TimeMs<PieceMs)return false;
    int MotionMs=PieceMs;
    PieceMs=TimeMs;
    auto Sink=[this](const QScore::FMessage& E){Notice(E);};
    const auto* ScoreEvents=CanonActive?QProgramme::Canon1919:QProgramme::Events;
    const int TotalEvents=CanonActive?int(UE_ARRAY_COUNT(QProgramme::Canon1919)):int(UE_ARRAY_COUNT(QProgramme::Events));
    while(IndexInPiece<TotalEvents&&ScoreEvents[IndexInPiece].Millis<=TimeMs)
    {
        const auto& E=ScoreEvents[IndexInPiece++];
        // Advance to each key contact before applying it. Process a chord in original order.
        if(E.Millis>MotionMs)Mechanics.Step(.001*double(E.Millis-MotionMs));
        MotionMs=E.Millis;
        const bool Ok=E.Kind==0?Concert.Down(E.Inst,E.Key,E.Force,E.Cents,E.Shade,Sink):
            E.Kind==1?Concert.Up(E.Inst,E.Key,Sink):E.Kind==2?Concert.Press(E.Inst,E.Key,E.Cents,Sink):
            E.Kind==3?Concert.Stop(E.Inst,E.Key,Sink):false;
        if(!Ok){Flush();return false;}
    }
    if(TimeMs>MotionMs)Mechanics.Step(.001*double(TimeMs-MotionMs));
    if(TimeMs>=PieceLength())
    {
        ResumesAt=double(Owner.GetWorld()->GetTimeSeconds())+.64;
        Flush();
    }
    return true;
}
#if !UE_BUILD_SHIPPING
// Offline camera rehearsals only. Use the exact screenshot index, not the
// wall clock or Tick count, so a delayed readback never omits an attack.
void FQilanScore::Film()
{
    const TCHAR* Cmd=FCommandLine::Get();
    int First=-1;
    if(!Enabled||Owner.StreamFPS||Owner.SequenceLength<=1||
       Owner.ShotNames.Num()!=1||!FParse::Value(Cmd,TEXT("QCanonFilm="),First)||First<0||First>=12000||
       !FParse::Param(Cmd,TEXT("RenderOffscreen"))||!FParse::Param(Cmd,TEXT("Unattended"))||
       FCString::Strifind(Cmd,TEXT("URL="))||!FApp::UseFixedTimeStep())return;
    const bool Walk=FParse::Param(Cmd,TEXT("QCanonWalk"));
    const int Local=Owner.ShotFrame<Owner.ShotDelay?Owner.ShotFrame-Owner.ShotDelay:Owner.SequenceIndex;
    const double FrameTime=FApp::GetFixedDeltaTime();
    if(!OnFilm)
    {
        if(!StartPiece(true))
        {
            UE_LOG(LogTemp,Error,TEXT("QILAN_FILM cannot start"));
            FPlatformMisc::RequestExitWithStatus(false,8);return;
        }
        OnFilm=true;
    }
    // An action begins 32 to 37 ms before its hammer reaches the string.
    const int T=FMath::Clamp(int(FMath::RoundToInt(1000.*double(First+Local)*FrameTime))+34,0,QProgramme::CanonEnd-1);
    if(!StepPiece(T))
    {
        UE_LOG(LogTemp,Error,TEXT("QILAN_FILM action rejected i=%d"),Local);
        FPlatformMisc::RequestExitWithStatus(false,8);return;
    }
    if(Walk)
    {
        // Tripod path sampled inside the verified 172 mm pedestrian clearance.
        // Feed the real portal controller. Never write slider progress or pose.
        struct FMarker{double S,X,Y,Yaw,Pitch;};
        static constexpr FMarker WalkKeys[]={
            {0.,39.35,17.1289,-14.,-29.},
            {1.75,39.35,17.1289,-5.,-22.},
            {2.45,39.02,17.1289,-13.,-13.},
            {5.85,39.02,13.13,20.,-8.},
            {8.45,41.75,13.13,86.,-3.},
            {10.45,41.75,13.13,-87.,-5.},
            {13.1,41.75,10.26,-96.,-13.},
            {15.1,41.75,10.26,-96.,-13.},
            {17.15,41.75,8.15,-179.,-7.},
            {18.4,41.75,8.15,-262.,-13.},
            {23.0,41.75,8.15,-262.,-13.},
            {24.5,41.75,8.15,-213.,-6.},
            {29.9,35.883,8.388,-355.,-6.},
            {31.55,35.883,8.388,-523.,-9.},
            {33.55,35.883,8.388,-536.,-10.},
            {35.8,33.627,8.177,-456.,-7.},
            {37.0,33.627,8.177,-362.,-10.},
            {42.9,33.627,8.177,-362.,-10.}};
        const double Sec=FMath::Max(0.,double(Local)*FrameTime);
        int J=1;
        while(J+1<int(UE_ARRAY_COUNT(WalkKeys))&&Sec>WalkKeys[J].S)++J;
        const auto& A=WalkKeys[J-1];const auto& B=WalkKeys[J];
        const double L=FMath::Clamp((Sec-A.S)/(B.S-A.S),0.,1.);
        const double U=L*L*(3.-2.*L);
        const FVector Position(100.*FMath::Lerp(A.X,B.X,U),100.*FMath::Lerp(A.Y,B.Y,U),-551.);
        Owner.SetActorLocationAndRotation(Position,FRotator(FMath::Lerp(A.Pitch,B.Pitch,U),FMath::Lerp(A.Yaw,B.Yaw,U),0.));
        const int Rule=(Sec>=13.30&&(Sec<18.83||Sec>=21.47)?1:0)+(Sec>=31.70&&(Sec<37.43||Sec>=40.47)?2:0);
        if(FilmRule!=Rule&&Owner.Portals)
        {
            const bool Ok1=Owner.Portals->Input((Rule&1)?TEXT("portal_Recital_open"):TEXT("portal_Recital_shut"));
            const bool Ok2=Owner.Portals->Input((Rule&2)?TEXT("portal_Prelude_open"):TEXT("portal_Prelude_shut"));
            if(!Ok1||!Ok2)
            {
                UE_LOG(LogTemp,Error,TEXT("QILAN_FILM door missing"));
                FPlatformMisc::RequestExitWithStatus(false,8);return;
            }
            FilmRule=Rule;
        }
    }
    Animate(0.);
    if(Local<0)return;
    // Read back the actual relative key transforms, not the score's desired
    // pitches. Two hex digits per key, from A0 to C8. The offline validator
    // checks event coverage, full strokes, releases and projected screen motion.
    uint8 Depth[88]={};
    int Measured=0,Missed=0;
    for(const auto& Key:Members)
    {
        if(Key.Desk!=0||Key.Slot<0||Key.Slot>=88||!IsValid(Key.Mesh))continue;
        const float Amount=Key.Previous;
        if(!(Amount>=0.f&&Amount<=1.001f)){++Missed;continue;}
        FTransform ExpectedPose=Key.Rest;
        ExpectedPose.SetRotation((FQuat(Key.Axis,Key.Angle*Amount)*Key.Rest.GetRotation()).GetNormalized());
        ExpectedPose.SetTranslation(Key.Rest.GetTranslation()+Key.Travel*Amount);
        if(!Key.Mesh->GetRelativeTransform().Equals(ExpectedPose,.0001))++Missed;
        Depth[Key.Slot]=uint8(FMath::Clamp(FMath::RoundToInt(Amount*255.f),0,255));
        ++Measured;
    }
    FString PressedKeys;PressedKeys.Reserve(176);
    static constexpr TCHAR Digits[]=TEXT("0123456789abcdef");
    for(const auto V:Depth){PressedKeys.AppendChar(Digits[V>>4]);PressedKeys.AppendChar(Digits[V&15]);}
    UE_LOG(LogTemp,Display,TEXT("QILAN_KEYS %d %d %d %s"),Local,Measured,Missed,*PressedKeys);
    const auto M=Acoustics();const auto& Air=M.Air;
    const FVector P=Owner.GetActorLocation()*.01;
    const FRotator Face=Owner.GetActorRotation();
    UE_LOG(LogTemp,Display,TEXT("QILAN_TAKE %d %d %d %d %d %.7f %.7f %.7f %.6f %.6f %d %d %d %d %d %d %d %d %d %.9f"),
        Local,First+Local,T,IndexInPiece,FilmRule,P.X,P.Y,P.Z,Face.Yaw,Face.Pitch,
        M.Pan[0],M.Level[0],Air.Gain,Air.Clear,Air.Focus,Air.Pan,Air.Zone,Air.Inner,Air.Outer,FrameTime);
}
#endif

void FQilanScore::Tick(double Dt)
{
    if(!Enabled)return;
    if(Playing()&&(!CanPlay()||(Owner.bStreaming&&Owner.bIdleStream)))Leave();
    RefreshLine();
    const bool Idle=Owner.bStreaming&&Owner.bIdleStream;
    const double Now=double(Owner.GetWorld()->GetTimeSeconds());
    if(AutoPiano&&!Idle&&!Playing()&&!Demonstrating()&&Now>=ResumesAt)StartPiece(true,true);
    // Prime the standalone sampler before the downbeat. The web client follows
    // the same score clock and never opens this local playback path.
    if(!Owner.bStreaming&&(Audio||InRoom()||(Demonstrating()&&(!Accompanying||Acoustics().Air.Gain>0))))Listen();
    if(Demonstrating()
#if !UE_BUILD_SHIPPING
       &&!OnFilm
#endif
       )
    {
        const double Elapsed=double(Owner.GetWorld()->GetTimeSeconds())-PieceOrigin;
        if(Idle||Elapsed>.001*PieceLength()+1.)Flush();
        else StepPiece(FMath::Max(PieceMs,int(Elapsed*1000.)));
    }
    for(int K=0;K<2;++K)
    {
        AmpLevel[K]*=FMath::Exp(-2.57*Dt);
        if(Concert.IsOn(K?QScore::Bass:QScore::Guitar))
            Owner.MEP.Frame.MusicW+=(K?10.7:7.1)+AmpLevel[K]*(K?56.2:35.8);
    }
    ContactTick(Dt);
    if(Playing()||Demonstrating()||RestTime>0.||ActiveContacts>0||Watching)
    {
        Animate(Dt);
        RestTime=FMath::Max(0.,RestTime-Dt);
    }
    if(Pianist)Pianist->Show(CanonActive?PieceMs:0,!Playing()&&(!Demonstrating()||CanonActive),InRoom());
}
FQilanScore::FStringStops FQilanScore::Stops(int Id,int Slot,int Except)const
{
    FStringStops State;
    for(int J=0;J<12;++J)
    {
        const FTip& F=Touch[J];
        if(J==Except||F.Id!=Id||F.Slot!=Slot)continue;
        if(F.StopCents<0)State.Stroked=true;
        else
        {
            State.Fingered=true;
            if(F.StopCents>State.Highest)State.Highest=F.StopCents;
        }
    }
    return State;
}
void FQilanScore::Raise(int Finger,bool Mute)
{
    if(Finger<0||Finger>=12)return;
    const auto Tip=Touch[Finger];
    if(Tip.Id<0)return;
    Touch[Finger]=FTip{};
    if(Tip.Id==QScore::Violin||QScore::Amplified(Tip.Id))
    {
        const auto Held=Stops(Tip.Id,Tip.Slot,Finger);
        // Lift the last bow even with a finger still stopping the string.
        // Open a held bow to the next finger or the nut when the stop leaves.
        if(!Held.Stroked&&(!Held.Fingered||Tip.StopCents<0))
        {
            if(Mute||Concert.Held(Tip.Id,Tip.Slot))
                Perform(Mute?3:1,Tip.Id,Tip.Slot,0,0,0,true);
        }
        else if(Concert.Nodes[Tip.Id][Tip.Slot].Offset!=Held.Highest)
            Perform(2,Tip.Id,Tip.Slot,0,Held.Highest,0,true);
        return;
    }
    if(Tip.Id==QScore::Zither&&Tip.Pressing)
    {
        // Recompute from surviving contacts, even if another hand is still
        // plucking. StopCents stores the individual pressure for left tips.
        const int Remaining=Stops(Tip.Id,Tip.Slot,Finger).Highest;
        if(Concert.Nodes[Tip.Id][Tip.Slot].Offset!=Remaining)
            Perform(2,Tip.Id,Tip.Slot,0,Remaining,0,true);
        return;
    }
    for(const auto& Other:Touch)
        if(Other.Id==Tip.Id&&Other.Slot==Tip.Slot&&Other.Pressing==Tip.Pressing)return;
    Perform(Tip.Pressing?2:(Mute?3:1),Tip.Id,Tip.Slot,0,0,0,true);
}
bool FQilanScore::Point(int Finger,int X,int Y,int Velocity,bool Drag)
{
    if(!Playing()||!CanPlay()||!Views[Desk].IsValidIndex(Angle)||!Views[Desk][Angle].Touchable||
       Finger<0||Finger>=12||X<0||Y<0||X>10000||Y>10000||Velocity<1||Velocity>127)return false;
    const auto& View=Views[Desk][Angle];
    const auto& Lens=*Owner.Lens;
    const FQuat Q=Lens.GetComponentQuat();
    const FVector Eye=Lens.GetComponentLocation();
    if(FVector::DistSquared(Eye,View.Eye)>.42)return false;
    const auto* Client=Owner.GetWorld()->GetGameViewport();
    const FIntPoint Size=Client&&Client->Viewport?Client->Viewport->GetSizeXY():FIntPoint(1920,1080);
    const double Aspect=Size.X>0&&Size.Y>0?double(Size.Y)/double(Size.X):.5625;
    const double Span=FMath::Tan(FMath::DegreesToRadians(.5*View.Fov));
    const FVector Direction=Q.RotateVector(FVector(1.,(X*.0002-1.)*Span,(1.-Y*.0002)*Aspect*Span)).GetSafeNormal();
    const auto Hit=QScore::Pick(QMusic::ToMetres(Eye*.01),QMusic::ToMetres(Direction),Targets.GetData(),Targets.Num(),3.35,Desk);
    auto& Tip=Touch[Finger];
    if(!Drag)Raise(Finger);
    if(Hit.instrument<0)
    {
        if(Drag&&(Desk==QScore::Piano||Desk==QScore::Bars))Raise(Finger);
        return false;
    }
    const bool String=Desk==QScore::Violin||QScore::Amplified(Desk);
    const bool Same=Tip.Id==Desk&&Tip.Slot==Hit.slot&&Tip.Pressing==Hit.toLeft;
    const int Bend=Hit.toLeft?QScore::ClampI(FMath::RoundToInt((1.-Hit.fraction)*210.),0,200):0;
    // A fresh attack near the bridge plays the current speaking length.
    // A slide starting on the neck holds the last fret at its far end.
    // For a body stroke over a held stop, never steal the fretting hand.
    // For the zheng, strongest left contact wins. Never sum pressures
    // beyond the existing range, or let a shallow touch flatten a deep one.
    const auto Other=(String||Hit.toLeft)?Stops(Desk,Hit.slot,Finger):FStringStops{};
    const bool FromNeck=Same&&Drag&&Tip.StopCents>=0;
    const bool FromStroke=Same&&Drag&&Tip.StopCents<0&&Other.Fingered;
    const bool OnNeck=String&&(FromNeck||(!FromStroke&&Hit.fraction<.757));
    const int Stop=OnNeck?QScore::Crown::Resolve(Targets[Hit.hit],Hit,
        QMusic::ToMetres(Eye*.01),QMusic::ToMetres(Direction),
        .0001*Span*std::sqrt(1.+Aspect*Aspect),FromNeck?Tip.StopCents:-1):(Hit.toLeft?Bend:-1);
    const int Cents=Stop>Other.Highest?Stop:Other.Highest;
    if(Same&&Drag)
    {
        if(!String&&!Hit.toLeft)return true;
        const int Shift=Cents;
        if(Concert.Nodes[Desk][Hit.slot].Offset!=Shift&&
           !Perform(2,Desk,Hit.slot,0,Shift,0,true))return false;
        Tip.StopCents=Stop;
        return true;
    }
    if(Tip.Id>=0)Raise(Finger);
    // Two fingers on one held key share its existing stroke. A release
    // of the last owner still goes through Raise. Keep mallet repetition,
    // external keyboard events, and all independent pedals unchanged.
    if(Desk==QScore::Piano&&Hit.slot<QScore::Soft&&Concert.Held(Desk,Hit.slot)&&!Blocked(Desk,Hit.slot))
    {
        for(const auto& OwnerTip:Touch)
        {
            if(OwnerTip.Id!=Desk||OwnerTip.Slot!=Hit.slot)continue;
            Tip=FTip{Desk,Hit.slot,false,-1};
            return true;
        }
    }
    // A lone neck tap still sounds. A second stopping finger changes only
    // pitch, retaining both the existing attack and any bow-release state.
    if(OnNeck&&(Other.Stroked||Other.Fingered))
    {
        if(Concert.Nodes[Desk][Hit.slot].Offset!=Cents&&
           !Perform(2,Desk,Hit.slot,0,Cents,0,true))return false;
        Tip=FTip{Desk,Hit.slot,false,Stop};
        return true;
    }
    const auto& Target=Targets[Hit.hit];
    int Color=0;
    if(String||Desk==QScore::Zither)Color=FMath::RoundToInt(145.*(Hit.fraction-.622));
    if(Desk==QScore::Kit||Desk==QScore::Bars)
    {
        const double Reach=QScore::CymbalReach(Hit,QMusic::ToMetres(Eye*.01),Targets.GetData(),Targets.Num());
        Color=FMath::RoundToInt((Reach-.414)*123.);
        if(Target.role!=QScore::Role::Pedal)Velocity=QScore::ClampI(FMath::RoundToInt(Velocity*(1.-.237*Reach)),1,127);
    }
    const bool Ok=Hit.toLeft?Perform(2,Desk,Hit.slot,0,Cents,0,true):
        Perform(0,Desk,Hit.slot,Velocity,Cents,QScore::ClampI(Color,-100,100),true);
    if(Ok)Tip=FTip{Desk,Hit.slot,Hit.toLeft,Stop};
    if(Ok&&Desk==QScore::Kit&&Hit.slot>=1&&Hit.slot<=4&&Target.round&&Target.role==QScore::Role::Drum)
    {
        // Perform has synchronously selected this hand and reset its aim.
        // Retarget only the just accepted pointer strike. Same-slot drags
        // return above and cannot move an already rebounding stick.
        const FVector At(Hit.point.x*100.,Hit.point.y*100.,Hit.point.z*100.);
        for(auto& Hand:Tools)
        {
            if(Hand.Id!=Desk||Hand.Bow||!Hand.Poses.IsValidIndex(Hand.Selected))continue;
            const auto& Pose=Hand.Poses[Hand.Selected];
            if(Pose.Slot!=Hit.slot||Pose.Surface<0)continue;
            const FQuat Basis=QMusic::Facing(Pose.Axis,Pose.Normal);
            const FVector Delta=Basis.UnrotateVector(At-Pose.At);
            const auto Aim=QMusic::DrumShift(Hit.slot,Delta.X*10.,Delta.Y*10.,Target.dims.x*500.,
                Pose.Axis,Pose.Normal,Hand.Pivot,Pose.Angle);
            Hand.SkinShift=Basis.RotateVector(FVector(.1*Aim.X,.1*Aim.Y,0.));
            Hand.SkinTurn=Aim.Yaw;
        }
    }
    if(Ok&&Desk==QScore::Bars&&Target.role==QScore::Role::Bar)
    {
        // Notice selected this hand synchronously. A repeated drag on the
        // same bar returned earlier. Non-pointer attacks retain zero shift.
        for(auto& Hand:Tools)
        {
            if(Hand.Id!=Desk||Hand.Bow||!Hand.Poses.IsValidIndex(Hand.Selected))continue;
            const auto& Pose=Hand.Poses[Hand.Selected];
            if(Pose.Slot!=Hit.slot||Pose.Surface<0)continue;
            const auto Aim=QMusic::BarOffset(Target,Hit.point,QMusic::ToMetres(Pose.At*.01),
                QMusic::ToMetres(Pose.Axis),QMusic::ToMetres(Pose.Normal),
                QMusic::ToMetres(Hand.Pivot*.01),Pose.Angle);
            Hand.SkinShift=FVector(Aim.Metres.x*100.,Aim.Metres.y*100.,0.);
            Hand.SkinTurn=Aim.Turn;
        }
    }
    if(Ok&&QScore::Amplified(Desk)&&!OnNeck&&!Hit.toLeft)
    {
        if(const auto* Wire=Members.FindByPredicate([this,&Hit](const FMember& Part)
            {return Part.Desk==Desk&&Part.Slot==Hit.slot&&!Part.IsBend;}))
            Mechanics.ShapePluck(Desk,Hit.slot,QScore::Pluck::PickPeak(Target,Hit,Concert,Wire->Angle,Velocity/127.f));
    }
    return Ok;
}
bool FQilanScore::Input(const FString& Op)
{
    if(!Enabled||Op.Len()<7||Op.Len()>27||!Op.StartsWith(TEXT("music_"),ESearchCase::CaseSensitive))return false;
    const TCHAR Kind=Op[6];
    if(Kind=='q'&&Op.Len()==7){Leave();return true;}
    if(Kind=='s'&&Op.Len()==7)
    {
        if(Demonstrating())ResumesAt=double(Owner.GetWorld()->GetTimeSeconds())+12.;
        if(Playing()||Demonstrating())Flush();
        return true;
    }
    if(Kind=='b'&&Op.Len()==7)return StartPiece();
    if(Kind=='c'&&Op.Len()==7)return StartPiece(true);
    int Values[6]={},N=0;
    bool Digit=false;
    for(int J=7;J<Op.Len();++J)
    {
        const auto C=Op[J];
        if(C=='_')
        {
            if(!Digit||N>=5)return false;
            ++N;Digit=false;
        }
        else if(C>='0'&&C<='9')
        {
            Values[N]=Values[N]*10+int(C-'0');
            if(Values[N]>10000)return false;
            Digit=true;
        }
        else return false;
    }
    if(!Digit)return false;
    ++N;
    const int Id=Values[0],Slot=Values[1];
    if(Kind=='v'&&N==2)return Play(Id,Slot);
    if(!Playing()||!CanPlay())return false;
    if(Kind=='a'&&N==2&&Id==Desk&&QScore::Amplified(Id)&&Slot<=1)
    {
        const bool G=Id==QScore::Guitar?Slot==1:Concert.Amp[0];
        const bool B=Id==QScore::Bass?Slot==1:Concert.Amp[1];
        Concert.Power(Owner.MEP.RecitalLive(),G,B,[this](const auto& E){Notice(E);});
        Owner.NextSignal=0.f;return true;
    }
    // h1_velocity_1 addresses only the sound of an already closed clutch.
    if(Kind=='h'&&N==3&&Id==QScore::Kit&&Id==Desk&&Values[2]==1)
    {
        const bool Ok=Concert.PedalTone(Slot,[this](const auto& E){Notice(E);});
        if(Ok)Owner.NextSignal=0.f;
        return Ok;
    }
    if(Kind=='h'&&N==2&&Id==QScore::Kit&&Id==Desk&&Slot>0&&Slot<=127)
    {
        const bool Ok=Concert.Down(Id,QScore::Clutch,Slot,0,0,[this](const auto& E){Notice(E);},true);
        if(Ok)Owner.NextSignal=0.f;
        return Ok;
    }
    if(Kind=='n'&&N==5)return Perform(0,Id,Slot,Values[2],Values[3],Values[4]-100);
    if(Kind=='u'&&N==2)return Perform(1,Id,Slot,0,0,0);
    if(Kind=='p'&&N==3)return Perform(2,Id,Slot,0,Values[2],0);
    if(Kind=='d'&&N==2)return Perform(3,Id,Slot,0,0,0);
    if((Kind=='t'||Kind=='g')&&N==4)return Point(Id,Slot,Values[2],Values[3],Kind=='g');
    if((Kind=='r'||Kind=='m')&&N==1&&Id<12){Raise(Id,Kind=='m');return true;}
    return false;
}
FString FQilanScore::Status()const
{
    if(!Enabled)return FString();
    const auto Mix=Acoustics();
    if(!InRoom()&&(!Demonstrating()||(Accompanying&&Mix.Air.Gain==0)))return TEXT(",\"score\":{\"room\":0}");
    const auto& Air=Mix.Air;
    FString Locks;
    for(int K:Obstructions)Locks+=FString::Printf(TEXT("%s%d"),Locks.IsEmpty()?TEXT(""):TEXT(","),K);
    FString Ears,Shades;
    for(int I=0;I<QScore::Desks;++I)
    {
        Ears+=FString::Printf(TEXT("%s%d,%d"),I?TEXT(","):TEXT(""),Mix.Pan[I],Mix.Level[I]);
        Shades+=FString::Printf(TEXT("%s%d"),I?TEXT(","):TEXT(""),QilanRearShade(Owner,I));
    }
    FString Rows;
    if(Serial>0&&(Playing()||ActiveContacts>0||RestTime>0.))
    {
        const unsigned int Total=FMath::Min(Serial,24u);
        for(unsigned int J=0;J<Total;++J)
        {
            const auto& E=Echos[(Serial+1-Total+J)%24u];
            Rows+=FString::Printf(TEXT("%s[%u,%d,%d,%d,%d,%d,%d]"),J?TEXT(","):TEXT(""),
                E.Serial,E.Code,E.Id,E.Slot,E.Velocity,E.Offset,E.Color);
        }
    }
    return FString::Printf(TEXT(",\"score\":{\"room\":%d,\"air\":[%d,%d,%d,%d,%d,%d,%d],\"near\":%d,\"id\":%d,\"lens\":%d,\"line\":%d,\"amps\":[%d,%d],\"pedals\":%d,\"note\":[%d,%d,%d,%d],\"notes\":%u,\"seq\":%u,\"piece\":%d,\"program\":%d,\"take\":%u,\"resident\":%d,\"pianist\":%d,\"impacts\":%u,\"ears\":[%s],\"shade\":[%s],\"locked\":[%s],\"touch\":[%s]}"),
        int(InRoom()),Air.Gain,Air.Clear,Air.Focus,Air.Pan,Air.Zone,Air.Inner,Air.Outer,
        Playing()?Desk:WithinReach(),Desk,Angle,int(Concert.Line),int(Concert.Amp[0]),int(Concert.Amp[1]),Concert.Pedals(),
        Concert.Current,Concert.Last,Concert.Cents,Concert.Level,Concert.Count,Serial,Accompanying?-1:PieceMs,int(CanonActive),Take,
        Accompanying?PieceMs:-1,int(Pianist.IsValid()),PhysicalAttacks,*Ears,*Shades,*Locks,*Rows);
}
bool FQilanScore::Native(APlayerController* PC)
{
    if(!Enabled||!PC||Owner.bStreaming)return false;
    if(!FApp::HasFocus())
    {
        if(Playing()||(Demonstrating()&&!Accompanying))Leave();
        return false;
    }
    if(!Playing()&&(InRoom()||(Demonstrating()&&!Accompanying))&&PC->WasInputKeyJustPressed(EKeys::F8))
    {
        if(Demonstrating()){ResumesAt=double(Owner.GetWorld()->GetTimeSeconds())+12.;Flush();}
        else StartPiece(PC->IsInputKeyDown(EKeys::LeftShift)||PC->IsInputKeyDown(EKeys::RightShift));
        return true;
    }
    if(Demonstrating()&&!Accompanying)return false;
    if(!Playing())
    {
        if(!PC->WasInputKeyJustPressed(EKeys::Enter)||!CanPlay())return false;
        const int Id=WithinReach();
        if(Id<0)return false;
        NativeEnabled=Play(Id,0);
        return NativeEnabled;
    }
    if(PC->WasInputKeyJustPressed(EKeys::Escape)||PC->WasInputKeyJustPressed(EKeys::Enter))
    {
        Leave();return true;
    }
    if(PC->WasInputKeyJustPressed(EKeys::Tab))Play(Desk,(Angle+1)%Views[Desk].Num());
    if(PC->WasInputKeyJustPressed(EKeys::BackSpace))Flush();
    const bool Shift=PC->IsInputKeyDown(EKeys::LeftShift)||PC->IsInputKeyDown(EKeys::RightShift);
    const int Velocity=Shift?116:PC->IsInputKeyDown(EKeys::LeftControl)?45:84;
    const int Change=int(PC->WasInputKeyJustPressed(EKeys::X))-int(PC->WasInputKeyJustPressed(EKeys::Z));
    if(Change)KeyShift=QScore::ClampI(KeyShift+Change,-4,4);
    if(PC->WasInputKeyJustPressed(EKeys::B)&&QScore::Amplified(Desk))
    {
        Input(FString::Printf(TEXT("music_a%d_%d"),Desk,!Concert.Amp[Desk==QScore::Bass?1:0]?1:0));
    }
    static const FKey Addresses[]={EKeys::A,EKeys::W,EKeys::S,EKeys::E,EKeys::D,EKeys::F,
        EKeys::T,EKeys::G,EKeys::Y,EKeys::H,EKeys::U,EKeys::J,EKeys::K,EKeys::O,EKeys::L,
        EKeys::P,EKeys::Semicolon,EKeys::C,EKeys::V,EKeys::SpaceBar};
    for(int I=0;I<20;++I)
    {
        const FKey& Key=Addresses[I];
        auto& TouchKey=Physical[I];
        if(PC->WasInputKeyJustPressed(Key))
        {
            if(I>=17&&Desk!=QScore::Piano)continue;
            int K=I,ShiftCents=0;
            if(Desk==QScore::Piano)K=I<17?39+KeyShift*12+I:88+I-17;
            if(Desk==QScore::Bars)K=7+KeyShift*12+I;
            if(Desk==QScore::Zither)K=QScore::ClampI(5+KeyShift*5,0,15)+I;
            if(Desk==QScore::Violin||QScore::Amplified(Desk))
            {
                const int Midi=(Desk==QScore::Violin?60:Desk==QScore::Guitar?48:36)+KeyShift*12+I;
                K=-1;
                for(int String=QScore::Keys[Desk]-1;String>=0;--String)
                {
                    const int Gap=(Midi-QScore::OpenNote(Desk,String))*100;
                    if(Gap<0||Gap>QScore::RangeCents(Desk))continue;
                    if(K<0)K=String;
                    if(!Concert.Held(Desk,String)){K=String;break;}
                }
                if(K<0)continue;
                ShiftCents=(Midi-QScore::OpenNote(Desk,K))*100;
                for(auto& Other:Physical)if(Other.Id==Desk&&Other.Slot==K)Other=FTip{};
            }
            if(Perform(0,Desk,K,Velocity,ShiftCents,0))TouchKey=FTip{Desk,K,false};
        }
        if(TouchKey.Id>=0&&!PC->IsInputKeyDown(Key))
        {
            Perform(1,TouchKey.Id,TouchKey.Slot,0,0,0);
            TouchKey=FTip{};
        }
    }
    const bool Down=PC->IsInputKeyDown(EKeys::LeftMouseButton);
    if(Down)
    {
        float X=0.f,Y=0.f;int32 W=0,H=0;
        PC->GetViewportSize(W,H);
        if(W>0&&H>0&&PC->GetMousePosition(X,Y))
            Point(0,FMath::RoundToInt(10000.*X/W),FMath::RoundToInt(10000.*Y/H),Velocity,NativeMouse);
        NativeMouse=true;
    }
    else if(NativeMouse){Raise(0,PC->IsInputKeyDown(EKeys::RightMouseButton));NativeMouse=false;}
    return true;
}
FString FQilanScore::Line()const
{
    if(Accompanying)
    {
        if(!InRoom())return FString();
        return FString::Printf(TEXT("%sCanon in D   %d:%02d   %sF8 pause"),Pianist?TEXT("Qixue   "):TEXT(""),
            PieceMs/60000,(PieceMs/1000)%60,WithinReach()>=0?TEXT("Enter   Play     "):TEXT(""));
    }
    if(Demonstrating())return FString::Printf(TEXT("%s   %d:%02d   F8 stop"),CanonActive?TEXT("Canon in D"):TEXT("Ensemble"),PieceMs/60000,(PieceMs/1000)%60);
    if(!Playing())return WithinReach()>=0?TEXT("Enter   Play     Shift F8   Canon in D     F8   Ensemble"):TEXT("Shift F8   Canon in D     F8   Ensemble");
    const auto& V=Views[Desk][Angle];
    const FString Pitch=Concert.Current!=Desk?TEXT("A4  440 Hz"):Desk==QScore::Kit?
        FString::Printf(TEXT("GM %d"),Concert.Cents/100):
        FString::Printf(TEXT("%.2f Hz"),QScore::Hertz(Concert.Cents*.01));
    const TCHAR* Act=!Concert.IsOn(Desk)?TEXT("Amplifier off"):(V.Touchable?TEXT("Click / drag"):TEXT("Inspection"));
    const TCHAR* Special=QScore::Amplified(Desk)?TEXT("B amp"):Desk==QScore::Piano?TEXT("C/V/Space pedals"):TEXT("Shift forte");
    return FString::Printf(TEXT("%s   %s   A W S E D F T G Y H U J K   Z/X range   %s   Tab camera   Enter leave"),*Pitch,Act,Special);
}
#include "QilanScoreProbe.inl"
