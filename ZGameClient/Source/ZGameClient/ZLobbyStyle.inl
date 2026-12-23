// Slate drawing helpers for the lobby and the two AI editors. Sizes are in the caller's safe area.
bool LobbyStyle() const { return !H.InBattle && H.Pane != AZBattleHUD::TitlePane; }

void Plank(float X, float Y, float Width, float Height, float R = 0)
{
    Box(X,Y+4,Width,Height,Hall::Ink,R);
    Gradient(X,Y,Width,Height,RGB(0xc58241),RGB(0x44201b),R);
    Gradient(X+2,Y+3,Width-4,Height-9,RGB(0xa56132),RGB(0x71351e),R);
    const int32 Boards = FMath::Max(1, FMath::RoundToInt(Width / (Height * 4.8f)));
    const float Span = (Width-8) / Boards;
    for (int32 I=0; I<Boards; ++I)
        Art(TEXT("common/lobby/wood"),X+4+I*Span,Y+5,Span,Height-15,false);
    Box(X+4,Y+Height-8,Width-8,2,RGB(0xe39d54));
}

void HallScene(float Header)
{
    Box(-W,-B,W*3,B*3,Hall::Ink);
    Art(TEXT("common/lobby/vista"),0,0,W,B,false);
    Gradient(0,0,W,B,RGB(0x193854,.75f),RGB(0x112536,.80f));
    Plank(0,0,W,Header);
}

void Board(float X, float Y, float Width, float Height, bool Parchment = false)
{
    const float K = Mobile ? .77f : 1.f;
    auto Layer = [&](float D, L Top, L Bottom)
    {
        const float Inset = D*K;
        Gradient(X+Inset,Y+Inset,Width-2*Inset,Height-2*Inset,Top,Bottom,(17-D)*K);
    };
    Box(X,Y+5*K,Width,Height,RGB(0x140f1d,.89f),17*K);
    Layer(0,Hall::Ink,Hall::Ink);
    Layer(3,RGB(0xffda88),RGB(0x89431e));
    Layer(5,RGB(0xa4562a),RGB(0x6b301b));
    Layer(9,RGB(0x361f28),RGB(0x221621));
    Layer(12,Parchment ? RGB(0xfff3cf) : RGB(0x25455e), Parchment ? RGB(0xf3d59c) : RGB(0x182b43));
    for (float CX : {X+11*K, X+Width-11*K})
        for (float CY : {Y+11*K, Y+Height-11*K})
        {
            Box(CX-6*K,CY-5*K,12*K,12*K,RGB(0x692e15),6*K);
            Gradient(CX-5*K,CY-5*K,10*K,10*K,RGB(0xffed98),RGB(0xff9206),5*K);
            Box(CX-3*K,CY-3*K,4*K,4*K,L::White,2*K);
        }
}

enum class EFinish { Blue, Amber, Green, Selected, Dimmed };
void Cap(float X,float Y,float Width,float Height,EFinish Finish,bool Hover=false)
{
    const int32 Id = int32(Finish);
    static const uint32 Light[] = {0x5484a6,0xffdb57,0xb9ef4a,0x41bafa,0x708296};
    static const uint32 Mid[]   = {0x284d6a,0xf89415,0x64af1b,0x2367b6,0x44566a};
    static const uint32 Shade[] = {0x142d4c,0xb54b0f,0x32720f,0x123d80,0x31465c};
    const float R = FMath::Min(13.f,Height*.22f), T = Height < 33 ? 1.6f : 2.6f;
    const L High = Hover ? FMath::Lerp(RGB(Light[Id]),L::White,.27f) : RGB(Light[Id]);
    Box(X,Y+T,Width,Height,Hall::Ink,R);
    Box(X,Y,Width,Height,Finish==EFinish::Selected ? Gold : Hall::Ink,R);
    Gradient(X+T,Y+T,Width-2*T,Height-2*T,High,RGB(Shade[Id]),R-T);
    Gradient(X+T,Y+2*T,Width-2*T,Height-4.5f*T,High,RGB(Mid[Id]),R-T);
    Box(X+R,Y+T,Width-2*R,1.5f,RGB(0xfff6c1,.68f),1);
}

void CheckSeal(float X,float Y,float Size)
{
    Box(X,Y,Size,Size,Hall::Ink,Size/2);
    Gradient(X+2,Y+2,Size-4,Size-4,RGB(0xbceb41),RGB(0x459917),Size/2-2);
    Art(TEXT("common/lobby/check"),X+Size*.1f,Y+Size*.1f,Size*.8f,Size*.8f);
}

void PaperTile(float X,float Y,float Width,float Height, L EdgeInk, L Color, float Thickness=3)
{
    Box(X,Y+3,Width,Height,RGB(0xa0642b,.8f),11);
    Box(X,Y,Width,Height,EdgeInk,11);
    Gradient(X+Thickness,Y+Thickness,Width-2*Thickness,Height-2*Thickness,
             FMath::Lerp(Color,RGB(0xfff9e5),.7f),Color,9);
}

void EmptyTile(float X,float Y,float Width,float Height)
{
    Box(X,Y,Width,Height,RGB(0xe4be84),10);
    const L Stroke = RGB(0xb07438);
    for (float I=6; I<Width-6; I+=10)
        for (float J : {Y,Y+Height-2}) Box(X+I,J,6,2,Stroke,1);
    for (float J=6; J<Height-6; J+=10)
        for (float I : {X,X+Width-2}) Box(I,Y+J,2,6,Stroke,1);
}

void Cover(const FString& Path,float X,float Y,float Width,float Height, float CenterY=.5f)
{
    const auto* Tex = H.Image(Path);
    if (!Tex) return;
    const float Scale = FMath::Max(Width/Tex->GetSizeX(),Height/Tex->GetSizeY());
    const float IW = Tex->GetSizeX()*Scale, IH = Tex->GetSizeY()*Scale;
    List.PushClip(FSlateClippingZone(Rect(X,Y,Width,Height)));
    Art(Path,X+(Width-IW)*.5f,Y+(Height-IH)*CenterY,IW,IH,false);
    List.PopClip();
}
