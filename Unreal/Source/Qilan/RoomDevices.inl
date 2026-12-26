// Physical inlays belong to the residence's two existing pickup bodies.
// Their collision envelopes and resting poses come from this same desk.bin.
namespace QDeskSurface {
struct FReader {
    TArray<uint8> Bytes;
    int32 At=0;
    bool Good=true;
    bool Open(const TCHAR* FileName=TEXT("desk.bin")){
        const FString Leaf=FPaths::GetCleanFilename(FString(FileName));
        if(Leaf!=TEXT("desk.bin") && Leaf!=TEXT("ports.bin") && Leaf!=TEXT("salon.bin"))return false;
        const FString File=FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir()/TEXT("RoomKit")/Leaf);
        const int64 N=IFileManager::Get().FileSize(*File);
        return N>1024 && N<32*1024*1024 && FFileHelper::LoadFileToArray(Bytes,*File) && Bytes.Num()==N;
    }
    uint32 Word(){
        if(!Good || At>Bytes.Num()-4){Good=false;return 0;}
        uint32 X;
        FMemory::Memcpy(&X,Bytes.GetData()+At,4);
        At+=4;
        return X;
    }
    float Real(float Bound=64.f){
        uint32 Raw=Word();
        float V;
        FMemory::Memcpy(&V,&Raw,4);
        if(!FMath::IsFinite(V) || FMath::Abs(V)>Bound){Good=false;return 0.f;}
        return V;
    }
    FVector Vec(float Bound=64.f){
        const float X=Real(Bound),Y=Real(Bound),Z=Real(Bound);
        return FVector(X,Y,Z);
    }
};

static UMaterialInstanceDynamic* Paint(AActor* Site,uint32 Type,const FVector& Base,float Finish,float Metal,float Normal,float Power){
    // Use the actual fine satin, resin and moulded grip textures in the
    // studio library, with distinct per-surface reflectance and normal gain.
    const TCHAR* Sources[]={
        TEXT("/Game/Qilan/Masters/M_base.M_base"),
        // Fine isotropic moulding grain. The old maquette coating carries
        // a printed construction grid visible across entire keycaps.
        TEXT("/Game/Qilan/Materials/MI_RallyBallSkin.MI_RallyBallSkin"),
        TEXT("/Game/Qilan/Materials/MI_WorkSteel.MI_WorkSteel"),
        TEXT("/Game/Qilan/Materials/MI_RubberFocus.MI_RubberFocus"),
        TEXT("/Game/Qilan/Masters/M_lamp.M_lamp")};
    if(Type>=UE_ARRAY_COUNT(Sources))return nullptr;
    UMaterialInterface* Source=LoadObject<UMaterialInterface>(nullptr,Sources[Type]);
    if(!Source || Base.GetMin()<0 || Base.GetMax()>1. || Finish<.09f || Metal<0 || Normal<0 || Power<0)return nullptr;
    auto* MID=UMaterialInstanceDynamic::Create(Source,Site);
    if(!MID)return nullptr;
    const bool Moulded=Type==1 || Type==3;
    // Keep the dielectric parts at a credible minimum diffuse return in
    // the dimmer corners. Metals retain their own conductive response.
    const float Floor=Type==1?.011f:Type==3?.007f:0.f;
    const float Response=Moulded?FMath::Clamp(Finish+(Type==1?.137f:.015f),.49f,.86f):Finish;
    FLinearColor Diffuse(float(Base.X),float(Base.Y),float(Base.Z));
    if(Moulded)Diffuse=FLinearColor(FMath::Min(Diffuse.R+Floor,1.f),FMath::Min(Diffuse.G+Floor,1.f),
                                   FMath::Min(Diffuse.B+Floor,1.f));
    MID->SetVectorParameterValue(TEXT("Pigment"),Diffuse);
    MID->SetScalarParameterValue(TEXT("Finish"),Response);
    MID->SetScalarParameterValue(TEXT("FieldFinish"),Response);
    MID->SetScalarParameterValue(TEXT("Metal"),Moulded?0.f:Metal);
    if(Normal>0)MID->SetScalarParameterValue(TEXT("NormalStrength"),Normal);
    if(Type==4){
        MID->SetScalarParameterValue(TEXT("Luminance"),Power);
        MID->SetScalarParameterValue(TEXT("Dimmer"),1.f);
    }
    return MID;
}

struct FMoving {
    TWeakObjectPtr<UProceduralMeshComponent> Mesh;
    FVector Origin;
    FQuat Orientation;
    float Travel=0.f;
    float Stop=0.f;
    float Angle=0.f;
    float DesiredAngle=0.f;
    float Tilt=0.f;
    float WheelStop=0.f;
    int32 Direction=0;
    bool Held=false;
};
// All RGB values below are in linear light. A profile changes only the
// moulded light guides and illuminated legends, never the lock/status LEDs.
struct FKeyLamp {
    TWeakObjectPtr<UMaterialInstanceDynamic> Material;
    uint32 Id=0;
    float Applied=-1.f;
    FLinearColor Neutral=FLinearColor::White;
    float U=-1.f;
    uint8 Accent=0;
    int32 Painted=0;
    float Multiplier=1.f;
    FKeyLamp(UMaterialInstanceDynamic* MID,uint32 Key) : Material(MID),Id(Key) {}
    void Zone(const FVector& Base,float Position,uint8 Focus){
        Neutral=FLinearColor(float(Base.X),float(Base.Y),float(Base.Z));
        U=FMath::Clamp(Position,0.f,1.f);
        Accent=Focus;
    }
    static uint8 Group(uint32 Key){
        if(Key==87 || Key==65 || Key==83 || Key==68 || (Key>=37 && Key<=40))return 3;
        if((Key>=96 && Key<=111 && Key!=108) || Key==144 || Key==269)return 4;
        return 0;
    }
    void Profile(int32 Mode){
        if(U<0.f || Painted==Mode)return;
        if(auto* MID=Material.Get()){
            const float Peak=FMath::Max3(Neutral.R,Neutral.G,Neutral.B);
            FLinearColor C=Neutral;
            Multiplier=1.f;
            if(Mode==1)C=FLinearColor(1.f,.40f,.047f)*Peak;
            if(Mode==2){
                const FLinearColor Left(.01f,.72f,1.f),Middle(.035f,.235f,1.f),Right(.85f,.07f,1.f);
                if(Id==400){
                    // The clear, grazing edges of the diffuser bloom well before
                    // its central facets. Keep the ends saturated as they turn.
                    const float Edge=2.f*FMath::Abs(U-.5f);
                    const float Trim=FMath::SmoothStep(.38f,1.f,Edge);
                    Multiplier=1.f-.51f*Trim;
                    // Per-LED drive. The strongly foreshortened tips reflect
                    // more neutral light than the middle of the optical guide.
                    static const FLinearColor Stops[]={
                        {0.f,.69f,1.f},{.088f,.466f,1.f},{.129f,.344f,1.f},{.17f,.235f,1.f},
                        {.254f,.163f,1.f},{.423f,.124f,1.f},{.579f,.086f,1.f},{.962f,.024f,1.f}};
                    C=Stops[FMath::Clamp(int32(U*8.f),0,7)]*Peak;
                }else{
                    C=(U<.5f?FMath::Lerp(Left,Middle,U*2.f):FMath::Lerp(Middle,Right,U*2.f-1.f))*Peak;
                }
            }
            if(Mode==3 || Mode==4){
                const bool Focus=(Accent==Mode || Id==400);
                if(Focus){
                    // The clear guide transmits green more strongly than
                    // the frosted number legends. Match them after diffusion.
                    const float MintBlue=Id==400?.409f:.30f;
                    C=(Mode==3?FLinearColor(1.f,.23f,.04f):FLinearColor(.035f,1.f,MintBlue))*Peak;
                    Multiplier=Id==400?1.f:1.26f;
                }else{
                    C=FLinearColor(.225f,.56f,1.f)*Peak;
                    Multiplier=.26f;
                }
            }
            C.A=1.f;
            MID->SetVectorParameterValue(TEXT("Pigment"),C);
            Painted=Mode;
        }
    }
};
struct FLightStyle {
    FVector Tint=FVector::ZeroVector;
    float Rough=0.f,Metal=0.f,Normal=0.f,Power=0.f;
};
// Static sections are partitioned once. Vertices on a material boundary
// deliberately keep the same coordinates, tangents, UVs and triangle order.
struct FGuideBatch {
    TArray<FVector> Points,Normals;
    TArray<FVector2D> UV;
    TArray<FColor> Colors;
    TArray<FProcMeshTangent> Tangents;
    TArray<int32> Faces;
    TMap<int32,int32> Remap;
};
// In an ultrawide or windowed local session the image may differ from the
// default streamed aspect. Fit the same viewport for picking and connector HUDs.
static double FrameHeight(const UCameraComponent* Lens){
    if(Lens && Lens->bConstrainAspectRatio && Lens->AspectRatio>.01f)
        return 1./Lens->AspectRatio;
    auto* World=Lens?Lens->GetWorld():nullptr;
    auto* Game=World?World->GetGameViewport():nullptr;
    const auto Pixels=Game && Game->Viewport?Game->Viewport->GetSizeXY():FIntPoint(0,0);
    return Pixels.X>0 && Pixels.Y>0?double(Pixels.Y)/Pixels.X:9./16.;
}
struct FMount {
    TWeakObjectPtr<UProceduralMeshComponent> Shell;
    TArray<FVector> Hull;
    FTransform Home=FTransform::Identity;
};
struct FKit {
    FMount Mounts[2];
    TFunction<bool(const FVector&,const FVector&,double)> Obstructed;
    TMap<uint32,FMoving> Moving;
    TArray<TWeakObjectPtr<UProceduralMeshComponent>> Solids;
    TArray<FKeyLamp> LightGuides;
    // Independent keyboard illumination. The mouse retains its own diffuser.
    // Each light is attached to the physical inlay rather than the video.
    double HitTime[350]={};
    int32 Brightness=3;
    int32 Tone=0;
    // The QPK3 keyboard deck has 109 fixed switch diffusers. Match their
    // actual local XY to the WASD, cursor and keypad clusters in millimetres.
    static uint8 DeckGroup(double X,double Y){
        if(X>151.)return 4;
        if(X>90. && Y>30.)return 3;
        if(FMath::Abs(Y-1.3)<.15 && FMath::Abs(X+145.875)<.15)return 3;
        if(FMath::Abs(Y-20.35)<.15 && X>-161. && X<-121.)return 3;
        return 0;
    }
    bool Partition(AActor* Site,UProceduralMeshComponent* Item,uint32 Id,const FLightStyle& Source,
                   const TArray<FVector>& V,const TArray<FVector>& Normals,const TArray<FVector2D>& Tex,
                   const TArray<FProcMeshTangent>& T,const TArray<FColor>& Grain,const TArray<int32>& Index,
                   int32 Section,int32& Extra,int32& Sections){
        const bool Mouse=Id==400u;
        TArray<int32> Zones;
        if(!Mouse){
            // Fixed-size rounded light guides, 72 vertices and 140 faces each.
            if(V.Num()!=109*72 || Index.Num()!=109*420)return false;
            int32 GameKeys=0,NumberKeys=0;
            for(int32 P=0;P<109;++P){
                FBox Bound(ForceInit);
                for(int32 I=0;I<72;++I)Bound+=V[72*P+I];
                const FVector Size=Bound.GetSize()*10.;
                if(FMath::Abs(Size.X-11.81)>.02 || FMath::Abs(Size.Y-10.98)>.02)return false;
                const FVector Local=Bound.GetCenter()*10.;
                const int32 Group=DeckGroup(Local.X,Local.Y);
                GameKeys+=Group==3?1:0;
                NumberKeys+=Group==4?1:0;
                const int32 Band=FMath::Clamp(int32(8.*(Local.X+237.5)/475.),0,7);
                Zones.Add(Band+8*Group);
            }
            if(GameKeys!=8 || NumberKeys!=17)return false;
        }
        TMap<int32,FGuideBatch> Batches;
        for(int32 I=0;I<Index.Num();I+=3){
            int32 Zone=0;
            if(Mouse){
                const FVector Local=(V[Index[I]]+V[Index[I+1]]+V[Index[I+2]])*(10./3.);
                // The emitter underneath the mouse is on the same material in
                // the file. It stays separate from the eight decorative LEDs.
                Zone=Local.Z>2.?FMath::Clamp(int32(8.*(Local.X+24.1)/59.9),0,7):-1;
            }else{
                const int32 Guide=I/420;
                if(Index[I]/72!=Guide || Index[I+1]/72!=Guide || Index[I+2]/72!=Guide)return false;
                Zone=Zones[Guide];
            }
            FGuideBatch& B=Batches.FindOrAdd(Zone);
            for(int32 D=0;D<3;++D){
                const int32 Src=Index[I+D];
                if(const int32* Known=B.Remap.Find(Src))B.Faces.Add(*Known);
                else{
                    const int32 To=B.Points.Add(V[Src]);
                    B.Faces.Add(To);B.Remap.Add(Src,To);B.Normals.Add(Normals[Src]);
                    B.UV.Add(Tex[Src]);B.Colors.Add(Grain[Src]);B.Tangents.Add(T[Src]);
                }
            }
        }
        if(!Batches.Num() || Batches.Num()>24 || (Mouse && Batches.Num()!=9))return false;
        const float Return=Mouse?1.f:.163f;
        const FVector Base=Source.Tint*Return;
        int32 Drawn=0;
        for(const auto& Entry:Batches){
            const FGuideBatch& B=Entry.Value;
            const int32 Target=Drawn==0?Section:Extra++;
            auto* Surface=Paint(Site,4,Base,Source.Rough,Source.Metal,Source.Normal,Source.Power/Return);
            if(!Surface)return false;
            Item->CreateMeshSection(Target,B.Points,B.Faces,B.Normals,B.UV,B.Colors,B.Tangents,false);
            Item->SetMaterial(Target,Surface);
            auto& Guide=LightGuides.Emplace_GetRef(Surface,Id);
            if(Entry.Key>=0)Guide.Zone(Base,(float(Entry.Key%8)+.5f)/8.f,uint8(Entry.Key/8));
            Drawn+=B.Faces.Num();
            ++Sections;
        }
        return Drawn==Index.Num();
    }
    void Strike(uint32 Id){
        if(!Id || Id>=UE_ARRAY_COUNT(HitTime))return;
        HitTime[Id]=FPlatformTime::Seconds();
        if(Id==313)Brightness=(Brightness+1)%5;
    }
    void Meter(float Day,uint32 Status,bool Powered){
        constexpr float Levels[]={0.f,.22f,.53f,1.f,1.43f};
        const float Target=.82f+Day*17.8f;
        const double Now=FPlatformTime::Seconds();
        for(auto& L:LightGuides){
            L.Profile(Tone);
            float Gain=L.Multiplier;
            if(L.Id==900u){
                // The translucent Caps lens has its own LED under the window.
                // No local guesses about toggles when Windows did not report.
                Gain=(Status&72u)==72u?1.8f:0.f;
            }else if(L.Id<400){
                // A dark translucent legend reflects much less skylight than
                // white paint. Compensate for daylight at the light source.
                const float Full=1.96f*(1.f+2.37f*FMath::SmoothStep(.025f,.61f,Day));
                Gain*=Full;
                if(L.Id!=310 && L.Id!=311)Gain*=Levels[Brightness];
                // These two legends double as indicators. Their minimum
                // brightness is independent of the general backlight knob.
                if((L.Id==144 && (Status&40u)==40u) || (L.Id==145 && (Status&24u)==24u))
                    Gain=FMath::Max(.42f*Full,1.58f*Gain);
                if(L.Id && L.Id<UE_ARRAY_COUNT(HitTime) && HitTime[L.Id]>0.){
                    const double Age=Now-HitTime[L.Id];
                    if(Age<.48)Gain*=1.f+.92f*float(1.-FMath::SmoothStep(.035,.48,Age));
                }
            }
            const float Dim=Powered?Target*Gain:0.f;
            if(FMath::Abs(L.Applied-Dim)<.006f)continue;
            if(auto* MID=L.Material.Get())MID->SetScalarParameterValue(TEXT("Dimmer"),Dim);
            L.Applied=Dim;
        }
    }
    uint32 Trial=0,Tested=0;
    double NextTest=0.;
    uint32 Presses=0,Last=0;
    bool Load(AActor* Site){
        FReader In;
        if(!Site || !In.Open() || In.Word()!=0x334b5051u)return false;
        const uint32 Paints=In.Word(),Parts=In.Word();
        if(!Paints || Paints>32 || Parts!=135)return false;
        TArray<UMaterialInstanceDynamic*> Palette;
        TMap<uint32,FLightStyle> Lamps;
        for(uint32 P=0;P<Paints;++P){
            const uint32 Type=In.Word();
            const FVector Base=In.Vec(1);
            const float Finish=In.Real(1),Metal=In.Real(1),Normal=In.Real(2),Power=In.Real(12);
            if(!In.Good)return false;
            auto* MID=Paint(Site,Type,Base,Finish,Metal,Normal,Power);
            if(!MID)return false;
            if(Type==4)Lamps.Add(P,FLightStyle{Base,Finish,Metal,Normal,Power});
            Palette.Add(MID);
        }
        int32 Vertices=0,Triangles=0,Sections=0;
        TSet<uint32> Ids;
        FVector BoardOrigin=FVector::ZeroVector;
        FQuat BoardRotation=FQuat::Identity;
        for(uint32 Part=0;Part<Parts;++Part){
            const uint32 Id=In.Word(),Count=In.Word(),Supports=In.Word();
            const FVector Center=In.Vec(3000);
            const float Yaw=In.Real(20);
            if(!In.Good || Id>411 || Ids.Contains(Id) || !Count || Count>Paints || Supports>64 ||
               Center.X<2517 || Center.X>2585 || Center.Y<360 || Center.Y>390 || Center.Z<442 || Center.Z>447)return false;
            Ids.Add(Id);
            const bool Body=Id==0 || Id==400;
            if(Body!=(Supports>=4))return false;
            TArray<FVector> Hull;
            for(uint32 Q=0;Q<Supports;++Q)Hull.Add(In.Vec(27));
            const FName Name(*FString::Printf(TEXT("Q_StudioInput_%03u"),Id));
            auto* Item=NewObject<UProceduralMeshComponent>(Site,Name);
            Site->AddInstanceComponent(Item);
            FMount& Mount=Mounts[Id>=400u?1:0];
            const FQuat Orientation=FRotator(0,Yaw,0).Quaternion();
            const FTransform Absolute(Orientation,Center);
            Item->SetMobility(EComponentMobility::Movable);
            if(Body){
                Mount.Home=Absolute;
                Mount.Hull=MoveTemp(Hull);
                Mount.Shell=Item;
                Item->SetupAttachment(Site->GetRootComponent());
            }else{
                if(!Mount.Shell.IsValid())return false;
                Item->SetupAttachment(Mount.Shell.Get());
            }
            // Express switches in their own moving chassis, including wheel axes.
            const FTransform Local=Body?Absolute:Absolute.GetRelativeTransform(Mount.Home);
            Item->SetRelativeTransform(Local);
            // The per-key hue follows the deck axis even when it is rotated.
            if(Id==0){BoardOrigin=Center;BoardRotation=Orientation;}
            else if(!Ids.Contains(0))return false;
            Item->SetGenerateOverlapEvents(false);
            Item->SetCanEverAffectNavigation(false);
            Item->bUseComplexAsSimpleCollision=false;
            Item->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Item->SetCastShadow(true);
            int32 Extra=int32(Count);
            for(uint32 Section=0;Section<Count;++Section){
                const uint32 Style=In.Word();
                const int32 N=int32(In.Word()),K=int32(In.Word());
                if(!In.Good || Style>=Paints || N<3 || N>180000 || K<3 || K>1500000 || K%3 ||
                   Vertices+N>390000 || Triangles+K/3>770000 || Sections>=620)return false;
                TArray<FVector> V,Normals;
                TArray<FVector2D> Tex;
                TArray<FProcMeshTangent> T;
                TArray<int32> Index;
                V.Reserve(N);Normals.Reserve(N);Tex.Reserve(N);T.Reserve(N);Index.Reserve(K);
                for(int32 J=0;J<N;++J){
                    const FVector Pos=In.Vec(30),A=In.Vec(1.01f);
                    const float U=In.Real(10),W=In.Real(10);
                    if(!In.Good || FMath::Abs(A.SizeSquared()-1.)>.006)return false;
                    V.Add(Pos);
                    Normals.Add(A);
                    Tex.Emplace(U,W);
                    const auto Abs=A.GetAbs();
                    const bool X=Abs.X>=Abs.Y && Abs.X>=Abs.Z;
                    const FVector B=X?FVector::RightVector:FVector::ForwardVector;
                    const FVector Tangent=(B-A*FVector::DotProduct(B,A)).GetSafeNormal();
                    const FVector Bitangent=(!X && Abs.Z>=Abs.Y)?FVector::RightVector:FVector::UpVector;
                    T.Emplace(Tangent,FVector::DotProduct(FVector::CrossProduct(A,Tangent),Bitangent)<0.);
                }
                for(int32 J=0;J<K;++J){
                    const uint32 I=In.Word();
                    if(!In.Good || I>=uint32(N))return false;
                    Index.Add(int32(I));
                }
                // Feed a different stable micro-surface seed into the coating
                // shader for every key. Preserve the supplied legend geometry.
                TArray<FColor> Grain;
                Grain.Init(FColor(255,uint8((Id*179u+Style*47u+63u)&255u),255,255),N);
                if((Id==0 && Style==19) || (Id==400 && Style==18)){
                    const FLightStyle* StyleData=Lamps.Find(Style);
                    if(!StyleData || !Partition(Site,Item,Id,*StyleData,V,Normals,Tex,T,Grain,Index,
                                                int32(Section),Extra,Sections))return false;
                    Vertices+=N;Triangles+=K/3;continue;
                }
                Item->CreateMeshSection(int32(Section),V,Index,Normals,Tex,Grain,T,false);
                auto* Surface=Palette[int32(Style)];
                constexpr float Opal=.163f;
                if(Id==0 && Style==10){
                    // desk.bin slot 10 belongs to the small Caps indicator.
                    Surface=Paint(Site,4,FVector(.34,.81,.93)*.064,.36f,0.f,0.f,4.24f/.064f);
                    if(!Surface)return false;
                    LightGuides.Emplace(Surface,900u);
                }else if(Id>=407 && Id<=410 && Style==4){
                    // The two shoulder and two console key tops have a fine,
                    // diffuse silver finish. Do not share the bright steel
                    // response of the scroll wheel or the keyboard roller.
                    const float Satin=Id<=408?.278f:.238f;
                    Surface=Paint(Site,1,FVector(Satin,Satin*1.015f,Satin*1.033f),
                                  Id<=408?.396f:.428f,0.f,.076f,0.f);
                    if(!Surface)return false;
                }else if(Id>=400 && Style==22){
                    // Light laser marks belong to the darker thumb controls.
                    Surface=Paint(Site,0,FVector(.147,.159,.184),.5f,.056f,0.f,0.f);
                    if(!Surface)return false;
                }else if(const FLightStyle* Lamp=Lamps.Find(Style)){
                    // M_lamp multiplies reflected and emitted light by Pigment.
                    // Keep status lenses separate from the decorative backlight.
                    const float Return=Id<400?Opal:1.f;
                    Surface=Paint(Site,4,Lamp->Tint*Return,Lamp->Rough,Lamp->Metal,Lamp->Normal,Lamp->Power/Return);
                    if(!Surface)return false;
                    auto& Guide=LightGuides.Emplace_GetRef(Surface,Id);
                    if((Id==0 && Style==14) || (Id>0 && Id<400 && Id!=310 && Id!=311)){
                        const double X=Id==0?-22.1:BoardRotation.UnrotateVector(Center-BoardOrigin).X;
                        Guide.Zone(Lamp->Tint*Return,float((X+23.75)/47.5),FKeyLamp::Group(Id));
                    }
                }
                Item->SetMaterial(int32(Section),Surface);
                Vertices+=N;Triangles+=K/3;++Sections;
            }
            if(Body){
                Solids.Add(Item);
                // Hands owns the only simulated convex shell. Duplicate static
                // chassis colliders would hold the lifted unit at its old pose.
            }else{
                auto& PartMotion=Moving.Add(Id);
                PartMotion.Mesh=Item;
                PartMotion.Origin=Local.GetLocation();
                PartMotion.Orientation=Local.GetRotation();
            }
            Item->RegisterComponent();
        }
        if(!In.Good || In.At!=In.Bytes.Num() || !Ids.Contains(0) || !Ids.Contains(400) ||
           !Moving.Contains(269) || !Moving.Contains(13) || !Moving.Contains(104) || !Moving.Contains(403))return false;
        for(uint32 Id=401;Id<=411;++Id)if(!Moving.Contains(Id))return false;
        UE_LOG(LogQilanRoom,Display,TEXT("ROOMLINK equipment loaded parts=%u sections=%d points=%d triangles=%d"),Parts,Sections,Vertices,Triangles);
        return true;
    }
    void Release(){
        for(auto& Pair:Moving){
            auto& M=Pair.Value;
            M.Held=false;
            M.Stop=0.f;
            M.WheelStop=0.f;
            M.Direction=0;
        }
    }
    // Local tactile preview: use the currently transformed triangles, including
    // cap travel. Never infer a Windows key code from a browser request.
    static bool Touch(UProceduralMeshComponent* Item,const FVector& Eye,const FVector& Ray,double& Nearest){
        if(!Item)return false;
        const auto& Pose=Item->GetComponentTransform();
        const FVector Origin=Pose.InverseTransformPosition(Eye);
        const FVector Dir=Pose.InverseTransformVectorNoScale(Ray);
        bool Found=false;
        for(int32 S=0;S<Item->GetNumSections();++S){
            const auto* Group=Item->GetProcMeshSection(S);
            if(!Group || !Group->bSectionVisible || !Group->SectionLocalBox.IsValid)continue;
            const auto Box=Group->SectionLocalBox.ExpandBy(.002);
            const FVector P=Box.GetCenter(),R=Box.GetExtent();
            if(!QRoom::Blocks({Origin.X,Origin.Y,Origin.Z},{Dir.X,Dir.Y,Dir.Z},Nearest,
                              {P.X,P.Y,P.Z},{R.X,R.Y,R.Z},1.,0.))continue;
            const auto& Faces=Group->ProcIndexBuffer;
            const auto& Points=Group->ProcVertexBuffer;
            for(int32 I=0;I<Faces.Num();I+=3){
                const FVector& A=Points[Faces[I]].Position;
                const FVector U=Points[Faces[I+1]].Position-A;
                const FVector V=Points[Faces[I+2]].Position-A;
                const FVector H=FVector::CrossProduct(Dir,V);
                const double Dot=FVector::DotProduct(U,H);
                if(FMath::Abs(Dot)<1.e-10)continue;
                const FVector W=Origin-A;
                const double B=FVector::DotProduct(W,H)/Dot;
                if(B<0. || B>1.)continue;
                const FVector Q=FVector::CrossProduct(W,U);
                const double C=FVector::DotProduct(Dir,Q)/Dot;
                if(C<0. || B+C>1.)continue;
                const double T=FVector::DotProduct(V,Q)/Dot;
                if(T>1. && T<Nearest){Nearest=T;Found=true;}
            }
        }
        return Found;
    }
    bool TryPress(const UCameraComponent* Lens,double X,double Y,bool WheelStudy){
        const double Now=FPlatformTime::Seconds();
        if(!Lens || Now<NextTest || X<0. || Y<0. || X>1. || Y>1.)return false;
        NextTest=Now+.035;
        const double W=FMath::Tan(FMath::DegreesToRadians(.5*Lens->FieldOfView));
        FVector Ray=Lens->GetComponentQuat().RotateVector(
            FVector(1.,(2.*X-1.)*W,(1.-2.*Y)*W*FrameHeight(Lens)).GetSafeNormal());
        if(auto* World=Lens->GetWorld()){
            auto* Game=World->GetGameViewport();
            auto* PC=World->GetFirstPlayerController();
            if(Game && Game->Viewport && PC){
                const auto Pixels=Game->Viewport->GetSizeXY();
                FVector Origin,Direction;
                if(Pixels.X>0 && Pixels.Y>0 && PC->DeprojectScreenPositionToWorld(
                    float(X*Pixels.X),float(Y*Pixels.Y),Origin,Direction) &&
                    !Direction.ContainsNaN() && Direction.Normalize())Ray=Direction;
            }
        }
        const FVector Eye=Lens->GetComponentLocation();
        uint32 Candidate=0;
        double Nearest=140.;
        for(const auto& Pair:Moving)
            if(Touch(Pair.Value.Mesh.Get(),Eye,Ray,Nearest))Candidate=Pair.Key;
        if(!Candidate || Candidate==411)return false;
        // Don't reach through the aluminium deck or the shell to a hidden part.
        double Limit=Nearest-.004;
        for(const auto& Body:Solids)
            if(Touch(Body.Get(),Eye,Ray,Limit))return false;
        if(Obstructed && Obstructed(Eye,Ray,Nearest))return false;
        auto& Part=Moving.FindChecked(Candidate);
        Tested=Candidate;
        if(Candidate==403 && WheelStudy){
            auto* Item=Part.Mesh.Get();
            if(!Item)return false;
            const double U=Item->GetComponentTransform().InverseTransformPosition(Eye+Nearest*Ray).X;
            Part.Direction=U<-.118?-1:U>.118?1:0;
            Part.WheelStop=.24f;
            Tested=uint32(413+Part.Direction);
        }else if(Candidate==350 || Candidate==403)Part.DesiredAngle+=.575f;
        else Part.Stop=.24f;
        Strike(Candidate);
        ++Trial;
        return true;
    }
    void Signal(uint32 Op,uint32 A,uint32 B,uint32 D){
        uint32 Id=0,Action=0;
        float Spin=0;
        if(Op==3){
            Id=A==13 && (D&1)?269:A;
            if(A==174 || A==175){
                if(B==2)return;
                Id=350;
                Spin=A==174?-.264f:.264f;
            }
            Action=B;
        }else if(Op==2 || Op==4){
            if(Op==2){Id=401;Action=0;}
            else if(D==1 || D==2){Id=401;Action=D;}
            else if(D==3 || D==4){Id=402;Action=D-2;}
            else if(D==5 || D==6){Id=403;Spin=D==5?.31f:-.31f;}
            else if(D>=8 && D<=13){
                Id=D<10?403:D<12?404:405;
                Action=1+(D&1u);
            }
        }
        if(auto* M=Moving.Find(Id)){
            if(Action!=2){++Presses;Last=Id;Strike(Id);}
            if(Spin!=0.f){M->DesiredAngle+=Spin;return;}
            M->Held=Action==1;
            if(Id==403 && Action==1){M->Direction=0;M->WheelStop=.066f;}
            if(Action!=2)M->Stop=.066f;
        }
    }
    void Tick(float Delta){
        const float Dt=FMath::Clamp(Delta,.001f,.066f);
        for(auto& Pair:Moving){
            auto& M=Pair.Value;
            auto* Item=M.Mesh.Get();
            if(!Item)continue;
            const uint32 Id=Pair.Key;
            if(Id==350 || Id==403){
                // Tilt, middle switch and axle spin are decoupled. A resting
                // axle can still be pressed or rocked without a spin event.
                const float Rock=M.WheelStop>0.f?float(M.Direction):0.f;
                const float Plunge=M.Held || (M.WheelStop>0.f && !M.Direction)?1.f:0.f;
                M.WheelStop=FMath::Max(0.f,M.WheelStop-Dt);
                if(M.Angle==M.DesiredAngle && M.Tilt==Rock && M.Travel==Plunge)continue;
                M.Angle=FMath::FInterpTo(M.Angle,M.DesiredAngle,Dt,27.f);
                if(FMath::Abs(M.Angle-M.DesiredAngle)<.0003f){
                    M.Angle=FMath::Fmod(M.DesiredAngle,2.f*PI);
                    M.DesiredAngle=M.Angle;
                }
                const FQuat Spin(FVector::ForwardVector,M.Angle);
                if(Id==403){
                    M.Tilt=FMath::FInterpConstantTo(M.Tilt,Rock,Dt,Rock!=0.f?33.f:21.f);
                    M.Travel=FMath::FInterpConstantTo(M.Travel,Plunge,Dt,Plunge>0.f?33.f:21.f);
                    const FQuat Tilt(FVector::RightVector,M.Tilt*.034906585f);
                    const FVector Stroke=M.Orientation.RotateVector(FVector(0.,0.,-.039*M.Travel));
                    Item->SetRelativeLocationAndRotation(M.Origin+Stroke,M.Orientation*Tilt*Spin);
                }else Item->SetRelativeRotation(M.Orientation*Spin);
                continue;
            }
            const float Target=(M.Held || M.Stop>0.f)?1.f:0.f;
            M.Stop=FMath::Max(0.f,M.Stop-Dt);
            if(Target==M.Travel)continue;
            M.Travel=FMath::FInterpConstantTo(M.Travel,Target,Dt,Target>0?33.f:21.f);
            if(Id==401 || Id==402){
                // Hinged at the far end of each shell. ~0.43 mm switch travel.
                Item->SetRelativeRotation(M.Orientation*FQuat(FVector::ForwardVector,M.Travel*.00675f));
            }else if(Id>=404 && Id<=410){
                // Local guide axes from the fitted shell, in centimetres.
                // The underside power slider is occluded on the mouse mat.
                static const FVector Stroke[]={
                    { .0489,-.0065, .0306},{ .0488,-.0100, .0297},{ .0580,-.0190, .0040},
                    { .0104, .0123,-.0388},{ .0112, .0148,-.0377},{-.0035, .0134,-.0512},
                    {-.0035, .0183,-.0591}};
                Item->SetRelativeLocation(M.Origin+M.Orientation.RotateVector(Stroke[Id-404]*M.Travel));
            }else{
                const float Stroke=(Id>305 || (Id>=173 && Id<=179))?.058f:.221f;
                Item->SetRelativeLocation(M.Origin-FVector(0.,0.,Stroke*M.Travel));
            }
        }
    }
};
}
