// Build headings and filters from the exported group table, keeping ungrouped rows.
TArray<int32,TInlineAllocator<8>> Groups, Subgroups;
for (const auto& Item : Table.Rows)
{
    const auto& Row = Item.Value;
    if (Row.Group && Table.Groups.Contains(Row.Group)) Groups.AddUnique(Row.Group);
    if (UI.Group && Row.Group==UI.Group && Row.Subgroup && Table.Groups.Contains(Row.Subgroup))
        Subgroups.AddUnique(Row.Subgroup);
}
Groups.Sort();
Subgroups.Sort();
auto GroupLabel = [&](int32 Id)
{
    FString Value=Table.Groups.FindRef(Id);
    Value.RemoveFromEnd(TEXT("指令"));
    Value.RemoveFromEnd(TEXT("AI"));
    return Value;
};
{
    const float QueryWidth=Subgroups.Num()?119:156;
    const float SX=1301-QueryWidth;
    if (Groups.Num())
    {
        const float GX=Subgroups.Num()?867:SX-149;
        const float GW=Subgroups.Num()?144:140;
        Metal(GX,95,GW,34);
        Label(UI.Group?GroupLabel(UI.Group):TEXT("全部类型"),GX+GW/2-9,112,GW-29,14.5f,Cream);
        Chevron(GX+GW-16,112,2,Gold);
        Tap(GX,95,GW,34,E::Filter,0);
        if (Subgroups.Num())
        {
            Metal(1020,95,SX-1029,34);
            Label(UI.Subgroup?GroupLabel(UI.Subgroup):TEXT("全部原则"),(1020+SX-9)*.5-9,112,SX-1059,14.5f,Cream);
            Chevron(SX-25,112,2,Gold);
            Tap(1020,95,SX-1029,34,E::Filter,1);
        }
    }
    Surface(SX,95,QueryWidth,34,Rim,Hall::Navy,Hall::Ink);
    Fill(SX+12,104,12,12,Muted,6); Fill(SX+13.5f,105.5f,9,9,Deep,5);
    Line(SX+22,114,SX+28,120,Muted);
    const FString Query=UI.Query.IsEmpty()?TEXT("搜索指令"):UI.Query;
    const float QueryW=FMath::Min(QueryWidth-59,Length(Query,14)+1);
    Label(Query,SX+34+QueryW*.5,112,QueryW,14,UI.Query.IsEmpty()?Muted:Paper);
    Tap(SX,95,QueryWidth,34,E::Search,0);
    if(!UI.Query.IsEmpty())
    {
        Cross(1286,112,Paper);
        Tap(1271,95,30,34,E::ResetSearch,0);
    }
    for(int T=0;T<5;++T)
    {
        const float X=763+109*T;
        const bool Current=Category==T;
        const auto& Cat=Book.Table(K(T));
        const bool Hover=!Mobile && FBox2D({X,153},{X+101,224}).IsInside(H.Pointer/Kx);
        Surface(X,153,101,71,Current?Gold:Hover?Hall::Brass:Hall::Ink,
                Current?Fills[T]*1.4f:Hall::Lake,Current?Fills[T]*.68f:Hall::Navy,8,Current?2.4f:1.5f);
        Label(FString::FromInt(Cat.Rows.Num()),X+15,165,26,12.5f,Current?Gold:Muted);
        Pic(Icons[T],X+34,160,33);
        Label(Labels[T],X+50,207,65,16.5f,Current?Cream:Dim);
        Tap(X,153,101,71,E::Tab,T);
        if(!Cat.Tip.IsEmpty()) Question(X+88,166,1+T,17);
        if(Current)
        {
            Line(X+46,223,X+50,227,Gold,3);
            Line(X+50,227,X+54,223,Gold,3);
        }
    }
    const auto Sections=UI.Sections(Book);
    auto& Scroll=H.AIGrid;
    if(UI.ResetGrid) {Scroll.Offset=0; UI.ResetGrid=false;}
    constexpr float Step=62, GridTop=233, View=418, HeaderH=35;
    float Content=5;
    for(const auto& Section:Sections)
        Content+=(Section.Group ? HeaderH : 0)+Step*FMath::DivideAndRoundUp(Section.Ids.Num(),3);
    BeginList(Scroll,760*Kx,GridTop*Kx,547*Kx,View*Kx,Step*Kx,Content*Kx);
    float Y=GridTop+4-Scroll.Offset/Kx;
    if(Sections.IsEmpty())
        Label(TEXT("没有找到匹配的指令"),1030,338,480,17,Hall::Ochre);
    for (const auto& Section:Sections)
    {
        if (Section.Group)
        {
            if (Y+HeaderH>GridTop && Y<GridTop+View)
            {
                const TCHAR* Marks[]={TEXT("common/lobby/condition"),TEXT("common/lobby/hp"),TEXT("common/lobby/human"),
                    TEXT("common/lobby/def"),TEXT("common/lobby/swords"),TEXT("card_hd/icons/career_6"),TEXT("common/lobby/reach")};
                const int32 Id=Section.Group;
                Pic(UI.Block==K::Condition ? Marks[Id>=1 && Id<=6 ? Id : 0] : Icons[Category],764,Y+6,18);
                FString Heading=GroupLabel(Id);
                if (Section.Subgroup) Heading+=TEXT("  ·  ")+GroupLabel(Section.Subgroup);
                const float HW=FMath::Min(425.f,Length(Heading,14.5f)+1);
                Label(Heading,789+HW/2,Y+15,HW,14.5f,Hall::Brown);
                Fill(798+HW,Y+15,495-HW,1,RGB(0xc99853));
                Line(1293,Y+15,1296,Y+12,Hall::Ochre,3);
                Line(1296,Y+12,1299,Y+15,Hall::Ochre,3);
            }
            Y+=HeaderH;
        }
        for (int J=0;J<Section.Ids.Num();++J)
        {
            const float BX=763+182*(J%3), BY=Y+Step*(J/3);
            if (BY+55<=GridTop || BY>=GridTop+View) continue;
            const int Id=Section.Ids[J];
            const auto& Row=Table.Rows.FindChecked(Id);
            const bool HasTip=!Row.Tip.IsEmpty();
            const bool Hover=!Mobile && FBox2D({BX,BY},{BX+173,BY+55}).IsInside(H.Pointer/Kx);
            const L Tint=Fills[Category];
            PaperTile(BX*Kx,BY*Kx,173*Kx,55*Kx,Hover?Hall::Brass:Tint,
                      FMath::Lerp(Cream,Inks[Category],.3f),2*Kx);
            Tap(BX,BY,173,55,E::Install,Id);
            if(HasTip) Question(BX+160,BY+12,100+Id,16);
            FString SText=Phrase(UI.Block,Id);
            SText.ReplaceInline(TEXT("大于等于"),TEXT(" ≥ "));
            SText.ReplaceInline(TEXT("小于"),TEXT(" < "));
            SText.ReplaceInline(TEXT("自身格内及邻近"),TEXT("自身及邻近"));
            for (const TCHAR* Token : {TEXT("{1}"),TEXT("{2}"),TEXT("{}"),TEXT("{c}"),TEXT("{f}")})
                SText.ReplaceInline(Token,TEXT("…"));
            const float Available=HasTip?137:153;
            // Keep a parameter well and its trailing percent sign on the same line.
            auto PaintLine = [&](const FString& V,float Center,float FS)
            {
                const int Count=V.Len()-V.Replace(TEXT("…"),TEXT("")).Len();
                const float Natural=Length(V,FS)+Count*(24-Length(TEXT("…"),FS));
                const float Scale=FMath::Min(1.f,Available/FMath::Max(1.f,Natural));
                float Cursor=BX+10;
                int Start=0;
                for (int N=0;N<=V.Len();++N)
                {
                    if(N<V.Len() && V[N]!=TEXT('…'))continue;
                    const FString Segment=V.Mid(Start,N-Start);
                    if(!Segment.IsEmpty())
                    {
                        const float PartW=Length(Segment,FS)*Scale;
                        Label(Segment,Cursor+PartW/2,Center,PartW+1,FS*Scale,Hall::Brown);
                        Cursor+=PartW;
                    }
                    if(N<V.Len())
                    {
                        const float PW=24*Scale;
                        Surface(Cursor+1,Center-8,PW-2,17,Tint,Hall::Navy,Hall::Lake,4);
                        Label(TEXT("…"),Cursor+PW*.5,Center-2,PW-3,12,Dim);
                        Cursor+=PW;
                    }
                    Start=N+1;
                }
            };
            if(Length(SText,15)+Row.Params.Num()*9<=Available+6)
                PaintLine(SText,BY+27,15);
            else
            {
                int Cut=FMath::DivideAndRoundUp(SText.Len(),2);
                if(SText[Cut]==TEXT('%'))--Cut;
                if(SText.EndsWith(TEXT("buff")) && Cut>SText.Len()-4) Cut=SText.Len()-4;
                PaintLine(SText.Left(Cut),BY+17,14.5f);
                PaintLine(SText.Mid(Cut),BY+38,14.5f);
            }
        }
        Y+=Step*FMath::DivideAndRoundUp(Section.Ids.Num(),3);
    }
    EndList();
}
