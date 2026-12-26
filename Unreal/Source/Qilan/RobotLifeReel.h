#pragma once

#include "CoreMinimal.h"

// One instance per output. Public methods are game-thread only.
// Open queues an index read. It does not read or decode the first frame.
// Request uses a zero-based absolute frame, including while the index loads.
// A successful Poll moves the most recently completed BGRA8 sRGB image out.
// Clear any previously uploaded texture when switching shows or losing power.
class FRobotLifeReel final
{
public:
    FRobotLifeReel();
    ~FRobotLifeReel();
    FRobotLifeReel(const FRobotLifeReel&) = delete;
    FRobotLifeReel& operator=(const FRobotLifeReel&) = delete;

    bool Open(const FString& Filename);
    void Close();
    bool Ready() const;
    bool Failed() const;
    int32 Width() const;
    int32 Height() const;
    int32 Count() const;
    int32 Fps() const;

    void Request(int32 FrameNumber);
    bool Poll(int32& FrameNumber, TArray<uint8>& OutBGRA);

private:
    struct FState;
    TSharedRef<FState, ESPMode::ThreadSafe> State;
};
