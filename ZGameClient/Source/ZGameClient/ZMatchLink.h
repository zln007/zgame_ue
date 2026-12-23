#pragma once
#include "ZMatch.h"

class FSocket;

namespace ZGame
{
// Two peers, one authoritative clock. The guest only sends intent. Only the host can seal a frame.
class FMatchLink
{
  public:
    FMatchLink() = default;
    FMatchLink(const FMatchLink&) = delete;
    FMatchLink& operator=(const FMatchLink&) = delete;
    ~FMatchLink();
    bool Listen(int32 Port, int32 MapId, int32 Seed, bool Auto, bool Loopback = false);
    bool Join(const FString& Address, int32 Port);
    int32 Port() const;
    bool Pump(FBattle& Game, FMatchSession& Match, double Seconds);
    bool Input(const FBattle& Game, FMatchSession& Match, FMatchInput In);
    bool Ready() const { return Started; }
    bool PendingSend() const { return !Out.IsEmpty(); }
    bool Settled() const { return Finished && !PendingSend(); }
    int32 AcknowledgedTick() const { return LastConfirmed; }
    int32 RepliedInputs() const { return ReplySeq; }
    TFunction<void(int32, int32, const FString&)> OnReceipt; // guest sequence, assigned tick, rejection
    int32 Side() const { return Host ? 0 : 1; }
    float Fraction(const FMatchSession& Match) const { return Host ? Match.Fraction() : float(ClientAge); }
    FString Error;
  private:
    FSocket* Listener = nullptr;
    FSocket* Peer = nullptr;
    bool Host = false, Started = false, Auto = false;
    int32 MapId = 0, Seed = 0, SentInputs = 0, ClientSeq = 0, HostSeq = 0;
    int32 ReplySeq = 0, LastConfirmed = -BattleTime::Countdown;
    bool Finished = false;
    double LastPacketTime = 0, ClientAge = 0;
    TArray<uint8> Out, In;
    TArray<FMatchCommand> Commands;
    TMap<int32, FAIRef> PeerTargets;
    enum class EPacket : int32 { Welcome = 1, Ack, Intent, Command, Seal, Confirm, TowerTarget, Receipt, Finish };
    void SendTargets(const TMap<int32, FAIRef>& Targets);
    void Send(EPacket Type, int32 A, int32 B, int32 C = 0, int32 D = 0, int32 E = 0);
    bool Handle(FBattle& Game, FMatchSession& Match, const int32* Packet);
    bool Setup(FBattle& Game, FMatchSession& Match);
    bool Fail(const TCHAR* Reason);
};
}
