// Local optics QA. Do not infer the main view's pixels from the requested resolution,
// the allocated scene texture extent or TSR history. Subscenes never qualify as the player.
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
#include "SceneView.h"
#include "SceneViewExtension.h"
#include "RendererInterface.h"
#include "Modules/ModuleManager.h"
#include "UnrealClient.h"
namespace MirrorViewport56
{
    class FObserver final : public FSceneViewExtensionBase
    {
        const void* ExpectedView=nullptr;
        FIntPoint Output=FIntPoint::ZeroValue,Target=FIntPoint::ZeroValue;
        FIntPoint PreviousPrimary=FIntPoint::ZeroValue,PreviousOutput=FIntPoint::ZeroValue;
        uint32 MatchingFrames=0;
        double Last=-100.;
        float Secondary=1.f;
    public:
        explicit FObserver(const FAutoRegister& AutoRegister) : FSceneViewExtensionBase(AutoRegister) {}
        virtual void PreRenderView_RenderThread(FRDGBuilder&,FSceneView& View) override
        {
            if (!View.Family || !View.Family->bIsMainViewFamily || !View.Family->RenderTarget || View.Family->Views.Num()!=1 ||
                View.bIsSceneCapture || View.bIsReflectionCapture || View.bIsPlanarReflection) return;
            ExpectedView=static_cast<const void*>(&View);
            Output=View.UnscaledViewRect.Size();
            Target=View.Family->RenderTarget->GetSizeXY();
            Secondary=View.Family->SecondaryViewFraction;
        }
        void Observe(FPostOpaqueRenderParameters& P)
        {
            if (P.Uid!=ExpectedView || !ExpectedView) return;
            ExpectedView=nullptr;
            const FIntPoint Primary=P.ViewportRect.Size();
            if (Primary.X<=0 || Primary.Y<=0 || Output.X<=0 || Output.Y<=0) return;
            const bool Changed=Primary!=PreviousPrimary || Output!=PreviousOutput;
            MatchingFrames=Changed ? 1u : MatchingFrames+1;
            PreviousPrimary=Primary;
            PreviousOutput=Output;
            const double Now=FPlatformTime::Seconds();
            if (!Changed && MatchingFrames!=3 && Now-Last<1.) return;
            Last=Now;
            const FDateTime Wall=FDateTime::UtcNow();
            const double UTC=double(Wall.ToUnixTimestamp())+.001*Wall.GetMillisecond();
            UE_LOG(LogTemp,Display,TEXT("ML56_RASTER primary=%dx%d image=%dx%d target=%dx%d secondary=%.5f stable=%u utc=%.3f"),
                Primary.X,Primary.Y,Output.X,Output.Y,Target.X,Target.Y,Secondary,MatchingFrames,UTC);
        }
    };
    static TSharedPtr<FObserver,ESPMode::ThreadSafe> Active;
    static FDelegateHandle Handle;
    static void Begin()
    {
        if (Active.IsValid() ||
            FPlatformMisc::GetEnvironmentVariable(TEXT("QILAN_LOCAL_PIXELS_56"))!=TEXT("1") ||
            !FCString::Strifind(FCommandLine::Get(),TEXT("-PixelStreamingURL=ws://127.0.0.1:8895"))) return;
        IRendererModule& Renderer=FModuleManager::GetModuleChecked<IRendererModule>(TEXT("Renderer"));
        Active=FSceneViewExtensions::NewExtension<FObserver>();
        Handle=Renderer.RegisterPostOpaqueRenderDelegate(
            FPostOpaqueRenderDelegate::CreateSP(Active.ToSharedRef(),&FObserver::Observe));
        UE_LOG(LogTemp,Display,TEXT("ML56_RASTER_OBSERVER private=1"));
    }
    static void End()
    {
        if (!Handle.IsValid()) return;
        if (auto* Renderer=FModuleManager::GetModulePtr<IRendererModule>(TEXT("Renderer")))
            Renderer->RemovePostOpaqueRenderDelegate(Handle);
        Handle.Reset();
        Active.Reset();
    }
    static void Settings(int32 Height)
    {
        if (!Active.IsValid()) return;
        auto Read=[](const TCHAR* Name)
        {
            const auto* C=IConsoleManager::Get().FindConsoleVariable(Name);
            return C ? C->GetFloat() : -1.f;
        };
        UE_LOG(LogTemp,Display,TEXT("ML56_REQUEST height=%d percentage=%.3f history=%.3f clamp=%.3f dynamic=%.2f clock=%.6f"),
               Height,Read(TEXT("r.ScreenPercentage")),Read(TEXT("r.TSR.History.ScreenPercentage")),
               Read(TEXT("r.ScreenPercentage.MaxResolution")),Read(TEXT("r.DynamicRes.OperationMode")),FPlatformTime::Seconds());
    }
}
#else
namespace MirrorViewport56 { static void Begin(){} static void End(){} static void Settings(int32){} }
#endif
