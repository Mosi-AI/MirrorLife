#include "RobotLifeReel.h"

#include "Async/Async.h"
#include "HAL/PlatformFile.h"
#include "HAL/PlatformFileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/Crc.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Modules/ModuleManager.h"

namespace RobotLifeReelWire
{
    constexpr int32 HeaderBytes = 32;
    constexpr int32 EntryBytes = 16;
    constexpr int32 MaxFrames = 1000000;
    constexpr uint32 MaxJpeg = 16u << 20;
    constexpr int64 MaxFile = int64(128) << 30;

    // Offsets may be unaligned. Never cast file bytes to a native struct.
    static uint32 U32(const uint8* P)
    {
        return uint32(P[0]) | uint32(P[1]) << 8 | uint32(P[2]) << 16 | uint32(P[3]) << 24;
    }
    static uint64 U64(const uint8* P)
    {
        return uint64(U32(P)) | (uint64(U32(P + 4)) << 32);
    }

    struct FInfo
    {
        int32 W = 0, H = 0, Fps = 0, Count = 0;
    };

    // Owned exclusively by the serial pool job, including open, seek and close.
    struct FFile
    {
        TUniquePtr<IFileHandle> Handle;
        TArray<uint8> Index;
        FInfo Info;

        bool Load(const FString& Filename)
        {
            Handle.Reset(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Filename));
            if (!Handle) return false;
            const int64 Size = Handle->Size();
            uint8 Header[HeaderBytes];
            if (Size < HeaderBytes + EntryBytes + 32 || Size > MaxFile ||
                !Handle->Read(Header, HeaderBytes) || U32(Header) != 0x31564c52u) return false;

            const uint32 W = U32(Header + 4), H = U32(Header + 8);
            const uint32 Rate = U32(Header + 12), Frames = U32(Header + 16);
            const uint64 Offset = U64(Header + 20);
            if (W < 16 || W > 4096 || H < 16 || H > 2160 || Rate < 1 || Rate > 60 ||
                Frames < 1 || Frames > uint32(MaxFrames) || Offset < HeaderBytes ||
                Offset > uint64(Size) || uint64(Size) - Offset != uint64(Frames) * EntryBytes) return false;

            Index.SetNumUninitialized(int32(Frames) * EntryBytes);
            if (!Handle->Seek(int64(Offset)) || !Handle->Read(Index.GetData(), Index.Num()) ||
                FCrc::MemCrc32(Index.GetData(), Index.Num(), FCrc::MemCrc32(Header, 28)) != U32(Header + 28))
                return false;

            uint64 Next = HeaderBytes;
            for (int32 At = 0; At < Index.Num(); At += EntryBytes)
            {
                const uint8* Entry = Index.GetData() + At;
                const uint32 Bytes = U32(Entry + 8);
                if (U64(Entry) != Next || Bytes < 32 || Bytes > MaxJpeg || Bytes > Offset - Next)
                    return false;
                Next += Bytes;
            }
            if (Next != Offset) return false;
            Info = {int32(W), int32(H), int32(Rate), int32(Frames)};
            return true;
        }

        bool Decode(IImageWrapperModule& Module, int32 Frame, TArray<uint8>& Pixels)
        {
            if (Frame < 0 || Frame >= Info.Count) return false;
            const uint8* Entry = Index.GetData() + Frame * EntryBytes;
            const int32 Bytes = int32(U32(Entry + 8));
            TArray<uint8> Encoded;
            Encoded.SetNumUninitialized(Bytes);
            if (!Handle->Seek(int64(U64(Entry))) || !Handle->Read(Encoded.GetData(), Bytes) ||
                Encoded[0] != 0xff || Encoded[1] != 0xd8 || Encoded[2] != 0xff ||
                Encoded[Bytes - 2] != 0xff || Encoded[Bytes - 1] != 0xd9 ||
                FCrc::MemCrc32(Encoded.GetData(), Bytes) != U32(Entry + 12)) return false;

            TSharedPtr<IImageWrapper> Codec = Module.CreateImageWrapper(EImageFormat::JPEG);
            if (!Codec || !Codec->SetCompressed(Encoded.GetData(), Bytes) ||
                Codec->GetWidth() != Info.W || Codec->GetHeight() != Info.H || Codec->GetBitDepth() != 8)
                return false;
            const ERGBFormat Format = Codec->GetFormat();
            if (Format != ERGBFormat::BGRA && Format != ERGBFormat::RGBA) return false;
            TArray64<uint8> Raw;
            if (!Codec->GetRaw(Raw) || Raw.Num() != int64(Info.W) * Info.H * 4) return false;
            if (Format == ERGBFormat::RGBA)
            {
                for (int32 At = 0; At < int32(Raw.Num()); At += 4) Swap(Raw[At], Raw[At + 2]);
            }
            Pixels = MoveTemp(Raw);
            return true;
        }
    };
}

struct FRobotLifeReel::FState final : TSharedFromThis<FState, ESPMode::ThreadSafe>
{
    FCriticalSection Guard;
    uint64 Serial = 0;
    FString Path;
    IImageWrapperModule* Module = nullptr;
    bool bBusy = false, bFailed = false;
    RobotLifeReelWire::FInfo Info;
    int32 Wanted = INDEX_NONE, Reading = INDEX_NONE, Pending = INDEX_NONE, Finished = INDEX_NONE;
    TArray<uint8> Output;

    // These two members are accessed only by Pump. A new job cannot begin
    // until the last one has released ownership under Guard.
    uint64 Installed = 0;
    TUniquePtr<RobotLifeReelWire::FFile> File;

    bool StartLocked()
    {
        if (bBusy) return true;
        if (!GThreadPool) return false;
        bBusy = true;
        (void)AsyncPool(*GThreadPool, [Keep = AsShared()] { Keep->Pump(); });
        return true;
    }

    void ResetLocked()
    {
        Info = {};
        Wanted = Reading = Pending = Finished = INDEX_NONE;
        Output.Reset();
    }

    void FailLocked()
    {
        ResetLocked();
        Path.Reset();
        Module = nullptr;
        bFailed = true;
    }

    bool Select(FString NewPath, IImageWrapperModule* NewModule, bool bInvalid)
    {
        TArray<uint8> Retired;
        FScopeLock Lock(&Guard);
        if (!bInvalid && !NewModule && Path.IsEmpty() && !bFailed) return true;
        ++Serial;
        Swap(Retired, Output);
        ResetLocked();
        Path = MoveTemp(NewPath);
        Module = NewModule;
        bFailed = bInvalid;
        if (!StartLocked())
        {
            FailLocked();
            return false;
        }
        return !bInvalid;
    }

    void Pump()
    {
        for (;;)
        {
            uint64 Job;
            FString NewPath;
            IImageWrapperModule* Decoder = nullptr;
            int32 Frame = INDEX_NONE;
            {
                FScopeLock Lock(&Guard);
                Job = Serial;
                if (Installed != Job)
                {
                    NewPath = Path;
                }
                else if (Pending != INDEX_NONE && Info.Count > 0)
                {
                    Frame = Reading = Pending;
                    Pending = INDEX_NONE;
                    Decoder = Module;
                }
                else
                {
                    bBusy = false;
                    return;
                }
            }

            if (Frame == INDEX_NONE)
            {
                File.Reset();
                Installed = Job;
                if (NewPath.IsEmpty()) continue;
                File = MakeUnique<RobotLifeReelWire::FFile>();
                if (!File->Load(NewPath)) File.Reset();
                FScopeLock Lock(&Guard);
                if (Serial != Job) continue;
                if (!File) FailLocked();
                else
                {
                    Info = File->Info;
                    if (Pending >= Info.Count) Pending = Wanted = INDEX_NONE;
                }
                continue;
            }

            TArray<uint8> Pixels;
            if (!File || !Decoder || !File->Decode(*Decoder, Frame, Pixels)) File.Reset();
            {
                FScopeLock Lock(&Guard);
                if (Serial != Job) continue;
                Reading = INDEX_NONE;
                if (!File)
                {
                    FailLocked();
                    continue;
                }
                // Always publish completed work from the current show. Discarding
                // every late frame would starve a screen when playback outruns IO.
                Swap(Output, Pixels);
                Finished = Frame;
            }
        }
    }
};

FRobotLifeReel::FRobotLifeReel() : State(MakeShared<FState, ESPMode::ThreadSafe>()) {}
FRobotLifeReel::~FRobotLifeReel() { Close(); }

bool FRobotLifeReel::Open(const FString& Filename)
{
    // The integrating code resolves the show ID against its own local list.
    // Never turn a player message, URL or network path into a file request.
    FString Local = Filename;
    Local.ReplaceInline(TEXT("\\"), TEXT("/"));
    if (Local.Len() > 32767 || !Local.EndsWith(TEXT(".rlv")) || Local.StartsWith(TEXT("//")) ||
        Local.Contains(TEXT("://")) || Local.Contains(TEXT("?")) || Local.Contains(TEXT("#")) ||
        Local.Mid(2).Contains(TEXT(":")) || FCString::Strlen(*Local) != Local.Len())
        return State->Select({}, nullptr, true);

    IImageWrapperModule* Module = FModuleManager::LoadModulePtr<IImageWrapperModule>(TEXT("ImageWrapper"));
    if (!Module) return State->Select({}, nullptr, true);
    return State->Select(Local, Module, false);
}

void FRobotLifeReel::Close() { State->Select({}, nullptr, false); }

bool FRobotLifeReel::Ready() const   { FScopeLock Lock(&State->Guard); return State->Info.Count > 0; }
bool FRobotLifeReel::Failed() const  { FScopeLock Lock(&State->Guard); return State->bFailed; }
int32 FRobotLifeReel::Width() const  { FScopeLock Lock(&State->Guard); return State->Info.W; }
int32 FRobotLifeReel::Height() const { FScopeLock Lock(&State->Guard); return State->Info.H; }
int32 FRobotLifeReel::Count() const  { FScopeLock Lock(&State->Guard); return State->Info.Count; }
int32 FRobotLifeReel::Fps() const    { FScopeLock Lock(&State->Guard); return State->Info.Fps; }

void FRobotLifeReel::Request(int32 FrameNumber)
{
    FScopeLock Lock(&State->Guard);
    if (State->Path.IsEmpty() || FrameNumber < 0 || FrameNumber >= RobotLifeReelWire::MaxFrames ||
        (State->Info.Count > 0 && FrameNumber >= State->Info.Count) || State->Wanted == FrameNumber)
        return;
    State->Wanted = FrameNumber;
    State->Pending = State->Reading == FrameNumber ? INDEX_NONE : FrameNumber;
    if (!State->StartLocked()) State->FailLocked();
}

bool FRobotLifeReel::Poll(int32& FrameNumber, TArray<uint8>& OutBGRA)
{
    TArray<uint8> Pixels;
    {
        FScopeLock Lock(&State->Guard);
        if (State->Finished == INDEX_NONE) return false;
        FrameNumber = State->Finished;
        State->Finished = INDEX_NONE;
        Swap(Pixels, State->Output);
    }
    OutBGRA = MoveTemp(Pixels);
    return true;
}
