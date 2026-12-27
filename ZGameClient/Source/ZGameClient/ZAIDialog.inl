// Popups block the two scroll areas without replacing either panel.
if(UI.Panel==P::Blocks && !UI.Help)
{
    if(const FZHit* First=H.AIDragSource())
    {
        const bool Moving=First->Index==int32(E::Grip);
        if (Moving || First->Index==int32(E::Install))
        {
            const float PX=H.Pointer.X/Kx, PY=H.Pointer.Y/Kx;
            Surface(PX-90,PY-49,180,43,Gold,Raised,Deep);
            Label(Moving ? FString::Printf(TEXT("规则 %d"),First->InlineLink+1) :
                UI.Label(Book,UI.Block,FAIRef{First->InlineLink}),PX,PY-28,166,15,Cream);
        }
    }
    return;
}
H.Hits.Reset();
Fill(0,0,1334,750,RGB(0x070512,.62f));
// Include the side margins on ultra-wide phones and letterboxed editor viewports.
Hit(-H.Origin.X/H.Ratio,-H.Origin.Y/H.Ratio,H.Screen.X/H.Ratio,H.Screen.Y/H.Ratio,A::EditAI,int32(E::Dismiss),0);
auto Dialog=[&](const FString& Caption,float X,float Y,float Width,float Height)
{
    Board(X*Kx,Y*Kx,Width*Kx,Height*Kx);
    if (UI.Panel!=P::Rename && UI.Panel!=P::NameCommand)
        Hit(X*Kx,Y*Kx,Width*Kx,Height*Kx,A::None);
    Label(Caption,X+Width/2,Y+28,Width-106,20,Cream);
    Fill(X+12,Y+55,Width-24,1.5f,Hall::Brass);
    Cross(X+Width-27,Y+27,Cream);
    Tap(X+Width-50,Y+5,45,43,E::Dismiss,0);
};
if(UI.Help)
{
    FString Heading=TEXT("AI 编排");
    FString Tip=TEXT("从上到下检查规则，只执行第一条命中的规则。找不到目标或所有行为都无法执行时，继续检查下一条。点选积木可替换指令，点击浅色参数框可修改数值。");
    if(UI.HelpTopic==-1)
    {
        Heading=TEXT("保存 AI");
        Tip=TEXT("保存为模板后，可以在载入模板中复用。保存并应用会更新当前兵种的 AI。");
    }
    else if(UI.HelpTopic>0 && UI.HelpTopic<=5)
    {
        Heading=Labels[UI.HelpTopic-1];
        Tip=Book.Tables[UI.HelpTopic-1].Tip;
    }
    else if(UI.HelpTopic>=100)
    {
        Heading=Phrase(UI.Block,UI.HelpTopic-100);
        Heading.RemoveFromEnd(TEXT("{}"));
        Tip=Table.Rows.FindChecked(UI.HelpTopic-100).Tip;
    }
    const int Lines=FMath::Max(1,FMath::DivideAndRoundUp(Tip.Len(),29));
    const float Height=102+Lines*30, Y=(750-Height)/2;
    Dialog(Heading,382,Y,570,Height);
    for(int I=0;I<Lines;++I) Label(Tip.Mid(I*29,29),667,Y+87+I*30,526,17,Paper);
    return;
}
if (UI.Panel==P::Commands)
{
    Dialog(TEXT("战场指令"),361,166,612,418);
    Label(TEXT("同名指令共用开关。开启后按规则顺序优先判断，未命中则继续普通规则。"),667,252,556,15,Dim);
    Btn(TEXT("+ 新建指令"),549,276,236,46,E::NewCommand,0,false,true);
    constexpr int PerPage=9;
    const int Pages=FMath::Max(1,FMath::DivideAndRoundUp(UI.CommandOptions.Num(),PerPage));
    const int CurrentPage=FMath::Clamp(UI.Page,0,Pages-1);
    if (UI.CommandOptions.IsEmpty())
        Label(TEXT("还没有指令。新建后可在其他规则和兵种中使用。"),667,415,535,17,Paper);
    for (int J=0;J<PerPage;++J)
    {
        const int I=CurrentPage*PerPage+J;
        if (!UI.CommandOptions.IsValidIndex(I)) break;
        const auto& Name=UI.CommandOptions[I];
        const float X=388+189*(J%3), Y=342+56*(J/3);
        Btn(Name,X,Y,128,46,E::BindCommand,I,Name==Rules[UI.Rule].CommandName);
        Btn({},X+132,Y,48,46,E::AskDeleteCommand,I);
        Label(TEXT("删除"),X+156,Y+23,42,14,Red);
    }
    if (CurrentPage>0) Btn(TEXT("上一页"),431,522,120,42,E::Page,CurrentPage-1);
    if (Pages>1) Label(FString::Printf(TEXT("%d / %d"),CurrentPage+1,Pages),667,543,132,16,Dim);
    if (CurrentPage+1<Pages) Btn(TEXT("下一页"),783,522,120,42,E::Page,CurrentPage+1);
    return;
}
if (UI.Panel==P::DeleteCommand)
{
    const auto& Name=UI.CommandOptions[UI.PendingCommand];
    Dialog(FString::Printf(TEXT("删除指令「%s」？"),*Name),355,236,624,278);
    Label(TEXT("将同时修改当前草稿、已保存的兵种方案和自定义模板。"),667,327,570,17,Paper);
    Label(TEXT("只删指令会将对应规则改为普通规则。"),667,367,570,16,Gold);
    Label(TEXT("连同规则删除后，若没有剩余规则，士兵将原地待命。"),667,398,570,16,Dim);
    Btn(TEXT("取消"),381,441,156,48,E::Dismiss,1);
    Btn(TEXT("只删指令"),549,441,182,48,E::ConfirmDeleteCommand,0);
    Btn(TEXT("连同规则删除"),743,441,210,48,E::ConfirmDeleteCommand,1,false,true);
    return;
}
if (UI.Panel==P::Rename || UI.Panel==P::NameCommand)
{
    const bool NamingCommand=UI.Panel==P::NameCommand;
    Dialog(NamingCommand?TEXT("新建战场指令"):TEXT("修改 AI 名称"),436,272,462,212);
    // The native input is centered on the same 1334 x 750 canvas.
    Btn(TEXT("取消"),468,418,189,46,E::Dismiss,1);
    Btn(NamingCommand?TEXT("使用指令"):TEXT("保存"),677,418,189,46,E::SaveName,0,false,true);
    return;
}
if (UI.Panel==P::Overwrite || UI.Panel==P::DeleteTemplate)
{
    const bool Delete=UI.Panel==P::DeleteTemplate;
    Dialog(Delete?TEXT("删除自定义模板？"):TEXT("覆盖自定义模板？"),405,263,524,224);
    const FString& TargetName=Lib.Templates[UI.PendingTemplate].Name;
    Label(TargetName,667,349,474,19,Gold);
    const FString Detail=Delete?TEXT("已应用的 AI 不受影响"):
        TargetName==UI.Name?TEXT("将用当前草稿替换原有规则"):FString::Printf(TEXT("将用「%s」替换此模板"),*UI.Name);
    Label(Detail,667,386,474,16,Dim);
    Btn(TEXT("取消"),448,419,208,47,E::Dismiss,1);
    Btn(Delete?TEXT("确认删除"):TEXT("确认覆盖"),678,419,208,47,E::ConfirmTemplate,0,false,true);
    return;
}
if (UI.Panel==P::Leave || UI.Panel==P::Remove)
{
    const bool Leave=UI.Panel==P::Leave;
    Dialog(Leave?TEXT("放弃未保存的修改？"):FString::Printf(TEXT("删除规则 %d？"),UI.PendingRule+1),441,290,452,170);
    Btn(TEXT("取消"),484,375,171,49,E::Dismiss);
    Btn(Leave?TEXT("放弃并返回"):TEXT("确认删除"),679,375,171,49,Leave?E::ConfirmBack:E::Remove,UI.PendingRule,false,true);
    return;
}
if(UI.Panel==P::Filter)
{
    const auto& Choices=UI.FilterSub?Subgroups:Groups;
    const int Current=UI.FilterSub?UI.Subgroup:UI.Group;
    const float X=UI.FilterSub?1019:Subgroups.Num()?867:1004;
    const float Step=FMath::Min(47.f,527.f/(Choices.Num()+1));
    Surface(X,135,227,14+(Choices.Num()+1)*Step,Gold,Panel,Deep);
    for (int J=-1;J<Choices.Num();++J)
    {
        const int Id=J<0?0:Choices[J];
        Btn(Id?GroupLabel(Id):UI.FilterSub?TEXT("全部原则"):TEXT("全部类型"),
            X+7,142+(J+1)*Step,213,Step-3,UI.FilterSub?E::Subgroup:E::Group,Id,Id==Current);
    }
    return;
}
if(UI.Panel==P::Library || UI.Panel==P::Save)
{
    const bool Save=UI.Panel==P::Save;
    constexpr float X=324, Width=686, RowX=X+20, RowW=Width-40, Step=50;
    Dialog(Save?TEXT("保存为模板"):TEXT("载入模板"),X,82,Width,586);
    const int CustomCount=Lib.Templates.Num();
    if(Save)
    {
        if(CustomCount<FAILibrary::MaxTemplates)
            Btn(TEXT("+ 保存到新位置"),RowX,150,RowW,44,E::NewTemplate,0,true);
        else
            Label(TEXT("模板已满，请选择要覆盖的自定义模板"),667,172,RowW,16,Gold);
        if(!CustomCount)
            Label(TEXT("还没有自定义模板"),667,394,RowW,17,Dim);
    }
    const auto IsLegacy=[](const FAIEntry& Item){ return !Item.Id.StartsWith(TEXT("unit-")); };
    const int Rows=CustomCount+(Save?0:Book.Titles.Num()+Algo::CountIf(Lib.Chips,IsLegacy));
    const float ListTop=Save?200:150;
    auto& Scroll=H.AITemplates;
    BeginList(Scroll,RowX*Kx,ListTop*Kx,(RowW+5)*Kx,(600-ListTop)*Kx,Step*Kx,Rows*Step*Kx);
    float RowY=ListTop-Scroll.Offset/Kx;
    auto TemplateRow=[&](const FString& Name,E Source,int Id,bool Selected)
    {
        const float Y=RowY;
        RowY+=Step;
        if(Y+44<=ListTop || Y>=600) return;
        const bool Custom=Source==E::LoadTemplate;
        const bool System=Source==E::Load;
        const float BodyW=Custom?RowW-96:RowW;
        Btn({},RowX,Y,BodyW,44,Save?E::AskOverwrite:Source,Id,Selected);
        const L Ink=System?SkyBlue:Custom?Green:Dim;
        Fill(RowX+10,Y+8,72,28,System?RGB(0x203959):Custom?RGB(0x1e4334):Panel,5);
        Label(System?TEXT("系统"):Custom?TEXT("自定义"):TEXT("旧版方案"),RowX+46,Y+22,66,14,Ink);
        const float TextW=FMath::Min(BodyW-112,Length(Name,16)+2);
        Label(Name,RowX+98+TextW*.5f,Y+22,TextW,16,Selected?Gold:Paper);
        if(Custom)
        {
            Btn({},RowX+RowW-88,Y,88,44,Save?E::AskOverwrite:E::AskDeleteTemplate,Id);
            Label(Save?TEXT("覆盖"):TEXT("删除"),RowX+RowW-44,Y+22,80,16,Save?Gold:Red);
        }
    };
    if(!Save)
        for(const auto& Item:Book.Titles)
            TemplateRow(Item.Value,E::Load,Item.Key,UI.Draft.TemplateId==Item.Key);
    for(int J=0;J<CustomCount;++J)
        TemplateRow(Lib.Templates[J].Name,E::LoadTemplate,J,UI.TemplateIndex==J);
    if(!Save)
        for(int J=0;J<Lib.Chips.Num();++J)
            if(IsLegacy(Lib.Chips[J])) TemplateRow(Lib.Chips[J].DisplayName(),E::LoadLegacy,J,UI.Chip==J);
    EndList();
    Fill(X+2,604,Width-4,1,Rim);
    if(!Save) Btn(TEXT("恢复默认"),RowX,614,126,42,E::Default);
    Label(FString::Printf(TEXT("自定义  %d / %d"),CustomCount,FAILibrary::MaxTemplates),667,635,186,15,Dim);
    Btn(TEXT("取消"),RowX+RowW-126,614,126,42,E::Dismiss,1);
    return;
}
TArray<TPair<int32,FString>> Items;
int Selected=INDEX_NONE;
if(auto* Ref=UI.Selected())
{
    const auto* Active=Table.Rows.Find(Ref->Id);
    if(Active && Active->Params.IsValidIndex(UI.Param))
    {
        const auto OwnedForm=CardInfo.LobbyForm();
        const auto& Spec=CardInfo.Spec(OwnedForm);
        const int32 Stars=CardInfo.BattleStars(0,OwnedForm);
        Selected=UI.Param?Ref->B:Ref->A;
        auto Available=[&](int V)
        {
            if(!V || UI.Param!=0 || !IsSkill(UI.Block,Ref->Id)) return true;
            return Spec.CastMode(V,Stars)==ECastMode::AI;
        };
        for(int V:Active->Params[UI.Param].Options)
            if(Available(V)) Items.Emplace(V,ParamText(UI.Block,*Ref,UI.Param,V));
    }
}
constexpr int Cols=3, Count=15;
const int Pages=FMath::Max(1,FMath::DivideAndRoundUp(Items.Num(),Count));
const int Page=FMath::Clamp(UI.Page,0,Pages-1);
constexpr float Step=59, Width=530;
const int Rows=FMath::Max(1,FMath::DivideAndRoundUp(FMath::Min(Count,Items.Num()-Page*Count),Cols));
const float Height=88+Rows*Step+(Pages>1?55:0), Y=(750-Height)*.5f;
const float X=(1334-Width)*.5f, CW=(Width-34)/Cols;
Dialog(FString(Labels[Category])+TEXT(" · 选择参数"),X,Y,Width,Height);
if(Items.IsEmpty()) Label(TEXT("当前兵种还没有可选的主动技能"),667,Y+95,Width-30,16,Dim);
for(int I=0;I<Count && Items.IsValidIndex(Page*Count+I);++I)
{
    const auto& Item=Items[Page*Count+I];
    Btn(Item.Value,X+20+I%Cols*CW,Y+71+(I/Cols)*Step,CW-6,Step-6,E::Value,Item.Key,Selected==Item.Key);
}
if(Pages>1)
{
    if(Page>0) Btn(TEXT("上一页"),X+Width-267,Y+Height-57,89,39,E::Page,Page-1);
    Label(FString::Printf(TEXT("%d / %d"),Page+1,Pages),X+Width-143,Y+Height-37,65,15,Dim);
    if(Page+1<Pages) Btn(TEXT("下一页"),X+Width-109,Y+Height-57,89,39,E::Page,Page+1);
}
