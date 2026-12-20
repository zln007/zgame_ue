#include "ZMatchLink.h"
#include "Misc/ByteSwap.h"
#include "IPAddress.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

namespace ZGame
{
namespace
{
constexpr int32 PacketBytes = 6 * sizeof(int32);
constexpr int32 MaxBuffer = 128 * 1024;

void CloseMatchSocket(FSocket*& Socket)
{
    if (!Socket) return;
    Socket->Close();
    ISocketSubsystem::Get()->DestroySocket(Socket);
    Socket = nullptr;
}
}

FMatchLink::~FMatchLink()
{
    CloseMatchSocket(Listener);
    CloseMatchSocket(Peer);
}

bool FMatchLink::Fail(const TCHAR* Reason)
{
    Error = Reason;
    CloseMatchSocket(Listener);
    CloseMatchSocket(Peer);
    return false;
}

int32 FMatchLink::Port() const
{
    return Listener ? Listener->GetPortNo() : 0;
}

bool FMatchLink::Listen(int32 Number, int32 Map, int32 MatchSeed, bool BothAuto, bool Loopback)
{
    if (Listener || Peer || Number < (Loopback ? 0 : 1) || Number > 65535) return false;
    auto* S = ISocketSubsystem::Get();
    auto Local = S->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
    if (Loopback) Local->SetLoopbackAddress();
    else Local->SetAnyAddress();
    Local->SetPort(Number);
    Listener = S->CreateSocket(NAME_Stream, TEXT("ZGame host"), FNetworkProtocolTypes::IPv4);
    if (!Listener || !Listener->SetNonBlocking() || !Listener->Bind(*Local) || !Listener->Listen(1))
        return Fail(TEXT("无法创建对战房间"));
    Host = true;
    MapId = Map;
    Seed = MatchSeed;
    Auto = BothAuto;
    return true;
}

bool FMatchLink::Join(const FString& Address, int32 Number)
{
    if (Peer || Listener || Number < 1 || Number > 65535) return false;
    auto* S = ISocketSubsystem::Get();
    auto Server = S->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
    bool Valid;
    Server->SetIp(*Address, Valid);
    if (!Valid) return Fail(TEXT("地址无效"));
    Server->SetPort(Number);
    Peer = S->CreateSocket(NAME_Stream, TEXT("ZGame guest"), FNetworkProtocolTypes::IPv4);
    if (!Peer || !Peer->SetNonBlocking()) return Fail(TEXT("无法加入对战"));
    Peer->SetNoDelay(true);
    // A nonblocking connect may be in progress. The welcome or timeout resolves it.
    Peer->Connect(*Server);
    return true;
}

void FMatchLink::Send(EPacket Type, int32 A, int32 B, int32 C, int32 D, int32 E)
{
    for (int32 N : {int32(Type), A, B, C, D, E})
    {
        const uint32 Word = NETWORK_ORDER32(uint32(N));
        Out.Append(reinterpret_cast<const uint8*>(&Word), sizeof(Word));
    }
}

// Send optional target overrides before Welcome / Ack on the same ordered stream.
void FMatchLink::SendTargets(const TMap<int32, FAIRef>& Targets)
{
    for (const auto& Pair : Targets)
        Send(EPacket::TowerTarget, Pair.Key, Pair.Value.Id, Pair.Value.A, Pair.Value.B);
}

bool FMatchLink::Setup(FBattle& Game, FMatchSession& Match)
{
    const int32 Index = Game.Maps.IndexOfByPredicate([&](const FRow& R) { return R->GetIntegerField(TEXT("id")) == MapId; });
    if (Index < 0 || !Game.ValidTowerTargets(Game.TowerTargets[0])) return false;
    // Direct matches keep fixed troops and equipment. Tower kinds and their targets are player choices.
    if (!Host)
    {
        Game.TowerTargets[1] = MoveTemp(Game.TowerTargets[0]);
        Game.TowerTargets[0] = MoveTemp(PeerTargets);
    }
    for (int32 Side : {0, 1})
    {
        Game.DefaultDeck(Side);
        Game.Loadouts[Side] = {};
        Game.Programs[Side].Reset();
        for (int32 I = 0; I < Game.PlayerCardCount; ++I)
        {
            auto& C = Game.Cards[I];
            C.Advanced = false;
            C.Stars = 4;
        }
        if (!Game.ValidDeck(Game.Deck[Side])) return false;
    }
    Game.Start(Index, Seed, HandRules::Enabled);
    Game.Auto = Game.RedAuto = Auto;
    Match.Begin(Game, Seed);
    return true;
}

bool FMatchLink::Input(const FBattle& Game, FMatchSession& Match, FMatchInput Request)
{
    if (!Started || !Error.IsEmpty() || Game.Winner != -2 || !Request.Valid(Game, Game.Tiles.Num())) return false;
    if (Host) return Match.Submit(Game, 0, Request);
    if (Out.Num() >= MaxBuffer) return false;
    Send(EPacket::Intent, ++ClientSeq, int32(Request.Op), Request.A, Request.B);
    return true;
}

bool FMatchLink::Handle(FBattle& Game, FMatchSession& Match, const int32* P)
{
    const auto Type = EPacket(P[0]);
    if (!Started)
    {
        if (Type == EPacket::TowerTarget)
        {
            const FAIRef Ref{P[2], P[3], P[4]};
            if (P[5] || Game.TowerRoot(P[1]) == INDEX_NONE || PeerTargets.Contains(P[1]) ||
                !Game.AI.ValidTowerTarget(Ref)) return false;
            PeerTargets.Add(P[1], Ref);
            return true;
        }
        if (Host)
        {
            if (Type != EPacket::Ack || uint32(P[1]) != FMatchSetup::RulesVersion) return false;
            if (Game.HandMode)
            {
                const FTowerLoadout Guest{{P[3], P[4], P[5]}};
                if (!Game.ValidTowers(Guest)) return false;
                Game.TowerSets[1] = Guest;
                Match.Tape.Setup.TowerSets[1] = Guest;
            }
            Game.TowerTargets[1] = MoveTemp(PeerTargets);
            Match.Tape.Setup.TowerTargets[1] = Game.TowerTargets[1];
            if (uint32(P[2]) != Game.StateHash()) return false;
        }
        else
        {
            if (Type != EPacket::Welcome || uint32(P[1]) != FMatchSetup::RulesVersion ||
                uint32(P[2]) != Game.MatchHash(HandRules::Enabled) ||
                (uint32(P[5]) >> (HandRules::Enabled ? 25 : 1)) != 0)
                return false;
            MapId = P[3];
            Seed = P[4];
            Auto = (P[5] & 1) != 0;
            if (HandRules::Enabled)
            {
                Game.TowerSets[1] = Game.TowerSets[0];
                for (int32 I = 0; I < HandRules::MaxTowerSlots; ++I)
                    Game.TowerSets[0].Kinds[I] = (P[5] >> (1 + 8 * I)) & 255;
                if (!Game.ValidTowers(Game.TowerSets[0])) return false;
            }
            if (!Setup(Game, Match)) return false;
            const auto& Guest = Game.TowerSets[1].Kinds;
            SendTargets(Game.TowerTargets[1]);
            Send(EPacket::Ack, FMatchSetup::RulesVersion, int32(Game.StateHash()), Guest[0], Guest[1], Guest[2]);
        }
        Started = true;
        return true;
    }
    if (Host)
    {
        if (Type == EPacket::Confirm)
            return P[1] >= BattleTime::FirstFrame && P[1] <= BattleTime::Limit &&
                Match.Tape.Hashes.IsValidIndex(P[1] - BattleTime::FirstFrame) &&
                Match.Tape.Hashes[P[1] - BattleTime::FirstFrame] == uint32(P[2]);
        if (Type != EPacket::Intent || P[1] != ++HostSeq || P[2] < 0 || P[2] > int32(EMatchOp::SellTower))
            return false;
        const FMatchInput Request{EMatchOp(P[2]), P[3], P[4]};
        if (!Request.Valid(Game, Game.Tiles.Num())) return false;
        // The host assigns both side and execution frame. Excess clicks cannot grow the queue.
        Match.Submit(Game, 1, Request);
        return true;
    }
    if (Type == EPacket::Command)
    {
        if (Commands.Num() >= 2 * FMatchSession::CommandsPerSide || P[1] != Game.Tick + 1 ||
            P[3] < 0 || P[3] > int32(EMatchOp::SellTower))
            return false;
        Commands.Add({P[1], P[2], Commands.Num(), {EMatchOp(P[3]), P[4], P[5]}});
        return true;
    }
    if (Type != EPacket::Seal || P[3] != Commands.Num() || !Match.Receive(Game, P[1], Commands, uint32(P[2])))
        return false;
    Commands.Reset();
    ClientAge = 0;
    Send(EPacket::Confirm, P[1], P[2]);
    return true;
}

bool FMatchLink::Pump(FBattle& Game, FMatchSession& Match, double Seconds)
{
    if (!Error.IsEmpty()) return false;
    if (Listener)
    {
        bool Pending = false;
        if (!Listener->HasPendingConnection(Pending)) return Fail(TEXT("监听失败"));
        if (!Pending) return true;
        Peer = Listener->Accept(TEXT("ZGame peer"));
        CloseMatchSocket(Listener);
        if (!Peer || !Peer->SetNonBlocking() || !Setup(Game, Match)) return Fail(TEXT("创建对战失败"));
        Peer->SetNoDelay(true);
        // One auto bit, then three 8-bit tower.xlsx kinds (zero denotes an empty slot).
        int32 Options = int32(Auto);
        if (Game.HandMode)
        {
            if (!Game.ValidTowers(Game.TowerSets[0])) return Fail(TEXT("防御塔配置无效"));
            for (int32 I = 0; I < HandRules::MaxTowerSlots; ++I)
                Options |= Game.TowerSets[0].Kinds[I] << (1 + 8 * I);
        }
        SendTargets(Game.TowerTargets[0]);
        Send(EPacket::Welcome, FMatchSetup::RulesVersion, int32(Game.MatchHash(HandRules::Enabled)), MapId, Seed, Options);
    }
    if (!Peer) return false;
    ClientAge = FMath::Min(BattleTime::Step, ClientAge + Seconds);
    // The transport timeout follows real time even in a paused, accelerated or benchmark world.
    const double Now = FPlatformTime::Seconds();
    if (LastPacketTime == 0)
        LastPacketTime = Now;
    uint32 Pending = 0;
    if (Peer->HasPendingData(Pending))
    {
        if (Pending > uint32(MaxBuffer - In.Num())) return Fail(TEXT("对战数据过多"));
        int32 Read = 0;
        const int32 At = In.AddUninitialized(Pending);
        if (!Peer->Recv(In.GetData() + At, Pending, Read) || Read <= 0) return Fail(TEXT("连接中断"));
        In.SetNum(At + Read, EAllowShrinking::No);
        int32 Offset = 0;
        while (In.Num() - Offset >= PacketBytes)
        {
            int32 P[6];
            for (int32& N : P)
            {
                uint32 Word;
                FMemory::Memcpy(&Word, In.GetData() + Offset, 4);
                N = int32(NETWORK_ORDER32(Word));
                Offset += 4;
            }
            if (!Handle(Game, Match, P))
                return Fail(TEXT("对战版本或数据不一致"));
            LastPacketTime = Now;
        }
        In.RemoveAt(0, Offset, EAllowShrinking::No);
    }
    if (Now - LastPacketTime > 20. || Peer->GetConnectionState() == SCS_ConnectionError)
        return Fail(TEXT("对战连接中断"));
    if (Started && Host && Game.Winner == -2)
    {
        const int32 Before = Match.Tape.Hashes.Num();
        Match.Advance(Game, Seconds);
        for (int32 I = Before; I < Match.Tape.Hashes.Num(); ++I)
        {
            const int32 Tick = I + BattleTime::FirstFrame;
            const int32 First = SentInputs;
            while (SentInputs < Match.Tape.Inputs.Num() && Match.Tape.Inputs[SentInputs].Tick == Tick)
            {
                const auto& C = Match.Tape.Inputs[SentInputs++];
                Send(EPacket::Command, Tick, C.Side, int32(C.Input.Op), C.Input.A, C.Input.B);
            }
            Send(EPacket::Seal, Tick, int32(Match.Tape.Hashes[I]), SentInputs - First);
        }
    }
    if (Out.Num() > MaxBuffer) return Fail(TEXT("对战连接超时"));
    if (!Out.IsEmpty())
    {
        int32 Sent = 0;
        if (!Peer->Send(Out.GetData(), Out.Num(), Sent))
        {
            if (ISocketSubsystem::Get()->GetLastErrorCode() == SE_EWOULDBLOCK)
                return true;
            return Fail(TEXT("对战发送失败"));
        }
        Out.RemoveAt(0, Sent, EAllowShrinking::No);
    }
    return true;
}
}
