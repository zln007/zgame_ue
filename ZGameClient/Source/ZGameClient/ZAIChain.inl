// ZAIView owns the coordinate transform and styles shared by the two lists.
auto IsSkill = [](K Type,int32 Id)
{
    return (Type == K::Condition && ((Id>=21 && Id<=24) || Id==27 || Id==28)) || (Type==K::Action && Id<=2);
};
auto ParamText = [&](K Type,const FAIRef& Ref,int32 I,int32 Value)
{
    if (Value<0) return FString(TEXT("…"));
    if (!I && IsSkill(Type,Ref.Id))
    {
        if (Value>=1 && Value<=4 && CardInfo.StarSkills.IsValidIndex(Value-1))
            return CardInfo.StarSkills[Value-1].Name;
        if (Value>=5 && CardInfo.Traits.IsValidIndex(Value-5))
            return CardInfo.Traits[Value-5].Name;
    }
    return UI.ParamLabel(Book,Type,Ref,I,Value);
};
auto Phrase = [&](K Kind,int32 Id)
{
    if (Id==FAIRef::And) return FString(TEXT("并且"));
    if (Id==FAIRef::Or) return FString(TEXT("或者"));
    const auto* Row = Book.Table(Kind).Rows.Find(Id);
    FString TextValue = Row ? Row->Name.TrimStartAndEnd() : FString();
    TextValue.RemoveFromStart(TEXT("当"));
    TextValue.RemoveFromEnd(TEXT("时"));
    TextValue.ReplaceInline(TEXT("选择可选目标血量最少的目标"),TEXT("血量最低的目标"));
    TextValue.ReplaceInline(TEXT("选择可选目标血量最多的目标"),TEXT("血量最高的目标"));
    TextValue.ReplaceInline(TEXT("选择可选目标血量"),TEXT("选择血量"));
    TextValue.ReplaceInline(TEXT("选择离自己"),TEXT("离自己"));
    TextValue.ReplaceInline(TEXT("个目标可选择"),TEXT("个目标"));
    return TextValue;
};
auto ActionName = [&](const FAIRule& R)
{
    const auto& Act = R.Actions[0];
    if (!Act.Id) return FString(TEXT("待选择行为"));
    if (Act.Id==1) return TEXT("释放") + ParamText(K::Action,Act,0,Act.A);
    if (Act.Id==3 && R.Target.Id==9) return FString(TEXT("攻击最近的目标"));
    if (Act.Id==3 && R.Target.Id==FAIRef::NearestEnemyUnit) return FString(TEXT("攻击最近的敌兵"));
    if (Act.Id==3 && R.Target.Id==FAIRef::NearestEnemyMine) return FString(TEXT("攻击最近可达的敌方金矿"));
    if (Act.Id==FAIRef::FocusAttack && R.Target.Id==FAIRef::NearestEnemyMine) return FString(TEXT("只攻击敌方金矿"));
    if (Act.Id==FAIRef::FocusAttack && R.Target.Id==FAIRef::NearestEnemyTower) return FString(TEXT("专攻最近可达的敌方防御塔"));
    if (Act.Id==3 && R.Target.Id==FAIRef::NearestInvader) return FString(TEXT("回防并攻击入侵目标"));
    if (Act.Id==3 && R.Target.Id==FAIRef::RallyEnemy)
        return TEXT("攻击集结点")+ParamText(K::Target,R.Target,0,R.Target.A)+TEXT("格内的敌兵");
    if (Act.Id==3 && R.Target.Id==FAIRef::LowestHPInRadius)
        return TEXT("攻击")+ParamText(K::Target,R.Target,0,R.Target.A)+TEXT("格内血量最少的目标");
    if (Act.Id==3 && R.Target.RadiusTarget())
        return TEXT("攻击")+ParamText(K::Target,R.Target,0,R.Target.A)+
            (R.Target.Id==FAIRef::NearestUnitInRadius?TEXT("格内最近的敌兵"):TEXT("格内最近的目标"));
    if (Act.Id==3 && R.Target.Id==FAIRef::EnemyCastle) return FString(TEXT("进攻敌方基地"));
    if (Act.Id==2 && Act.A==0 && !R.Target.Id) return FString(TEXT("待命，不释放技能"));
    if (Act.Id==3 && R.Target.Id==3) return FString(TEXT("优先攻击血量最低的目标"));
    if (Act.Id==3 && R.Target.Id==2)
        return FString(R.Modifier.Id==1 ? TEXT("锁定并攻击当前目标") : TEXT("攻击当前目标"));
    if (Act.Id==6 && Act.A==2) return FString(TEXT("向敌方基地推进"));
    return UI.Label(Book,K::Action,Act);
};
{
    auto& Scroll = H.AIChain;
    constexpr float ViewY=144, ViewH=509, X=79, Width=636;
    TArray<float,TInlineAllocator<FAIProgram::MaxRules>> Heights;
    float Content=9, ActiveTop=0;
    for (int I=0; I<Rules.Num(); ++I)
    {
        const auto& R=Rules[I];
        if (I==UI.Rule) ActiveTop=Content;
        const float Height=UI.Folded ? 88 : I!=UI.Rule ? 74 :
            255+64*FMath::Max(0,(R.Conditions.Num()-1)/2)+46*(R.Actions.Num()-1);
        Heights.Add(Height);
        Content += Height+10;
    }
    BeginList(Scroll,22*Kx,ViewY*Kx,704*Kx,ViewH*Kx,55*Kx,Content*Kx);
    if (UI.Reveal)
    {
        const float Top = ActiveTop*Kx, End = Top+Heights[UI.Rule]*Kx;
        if (Top < Scroll.Offset || End > Scroll.Offset+ViewH*Kx)
            Scroll.Offset=FMath::Clamp((ActiveTop-9)*Kx,0.f,Scroll.MaxOffset);
        UI.Reveal=false;
    }
    float Y=ViewY+9-Scroll.Offset/Kx;
    for (int I=0; I<Rules.Num(); ++I)
    {
        const auto& R=Rules[I];
        const bool Open=!UI.Folded && I==UI.Rule;
        const float Height=Heights[I], Mid=Y+22;
        if (Y+Height+24<ViewY || Y>ViewY+ViewH) {Y+=Height+10; continue;}
        if (I+1<Rules.Num())
        {
            Fill(53,Y+31,1.5,Height+3,RGB(0x98794e));
            Chevron(54,Y+Height+5,2,Gold);
        }
        const L Border=Open ? RGB(0xffc53a) : Rim;
        const L Body=RGB(0x192f47);
        Surface(X,Y,Width,Height,Border,Open?Body:RGB(0x305778),Body,6,Open?1.4f:1.f);
        if (Open)
        {
            const float DH=FMath::Min(Height-48,295.f);
            const float DY=Y+Height-1.6f-DH, DX=X+Width-287;
            DetailBackdrop(CardInfo,Form,DX*Kx,DY*Kx,285*Kx,DH*Kx);
            TArray<FSlateGradientStop> Fade;
            Fade.Emplace(FVector2f(0,0),Body);
            Fade.Emplace(FVector2f(125*S*Kx,0),RGB(0x192f47,.14));
            Fade.Emplace(FVector2f(285*S*Kx,0),RGB(0x192f47,0));
            Draw::MakeGradient(List,++Z,Rect(DX*Kx,DY*Kx,285*Kx,DH*Kx),MoveTemp(Fade),Orient_Vertical);
            if (Height>345)
                Gradient(DX*Kx,DY*Kx,285*Kx,60*Kx,Body,RGB(0x192f47,0));
            const float UnitSize=DH*.73f;
            Unit(CardInfo,(X+Width-UnitSize-12)*Kx,(Y+Height-UnitSize-5)*Kx,UnitSize*Kx,UnitSize*Kx,EUnitView::Detail,0,Form);
            Gradient((X+2)*Kx,(Y+1.6)*Kx,(Width-4)*Kx,44*Kx,RGB(0x396eac),RGB(0x254575),4*Kx);
            Fill(X+1,Y+45,Width-2,1,RGB(0x766049));
        }
        Tap(32,Y,X+Width-32,Height,E::Select,I);
        // Numbered pennant and grip; whole collapsed card remains tappable.
        const float NY=Y+9;
        const L Flag=Open?RGB(0xe4a345):RGB(0x39618c);
        for (int J=0;J<2;++J)
        {
            const float In=J*1.2f;
            Fill(38+In,NY+In,31-2*In,25-In,J?Flag:Gold);
            for(int T=0;T<7;++T)
                Fill(38+In+T*2,NY+25+T-In,31-2*In-4*T,1.3,J?Flag:Gold);
        }
        Label(FString::FromInt(I+1),53.5f,NY+13,26,19,Open?Deep:Gold);
        for (int J=0;J<6;++J) Fill(X+12+(J%2)*5,Mid-7+(J/2)*6,2.4,2.4,Muted,1);
        Tap(X,Y,26,42,E::Grip,I);
        if (Open) Chevron(X+35,Mid,2.5,Cream);
        else { Line(X+33,Mid-5,X+38,Mid,Cream); Line(X+38,Mid,X+33,Mid+5,Cream); }
        Label(FString::Printf(TEXT("规则 %d"),I+1),X+76,Mid,58,17,Cream);
        const FString Summary=ActionName(R);
        constexpr float CopyX=X+Width-169, CopyW=46, StateW=62;
        const float SummaryW=FMath::Min(CopyX-10-StateW-(X+132),Length(Summary,16)+1);
        Fill(X+110,Mid-1.5,3,3,Muted,1.5);
        Label(Summary,X+122+SummaryW*.5f,Mid,SummaryW,16,Paper);
        const float StateX=X+132+SummaryW;
        const L StateInk=R.Complete?RGB(0x9be5ae):Gold;
        Surface(StateX,Mid-10,StateW,20,R.Complete?RGB(0x4e7863):RGB(0xaa8153),R.Complete?RGB(0x243937):RGB(0x473523),Deep,3);
        if (R.Complete)
        {
            Line(StateX+5,Mid,StateX+9,Mid+4,StateInk);
            Line(StateX+9,Mid+4,StateX+16,Mid-4,StateInk);
        }
        Label(R.Complete?TEXT("已配置"):TEXT("待补全"),StateX+(R.Complete?38:31),Mid,43,12.5f,StateInk);
        Metal(CopyX,Mid-14,CopyW,28);
        Label(TEXT("复制"),CopyX+CopyW*.5f,Mid,CopyW-6,15,Full?Rim:Cream);
        Tap(CopyX-2,Mid-18,CopyW+4,36,E::CopyRule,I);
        for(int J=0;J<3;++J)
        {
            const float BX=X+Width-113+J*36;
            const bool Enabled=J==0?I>0:J==1?I+1<Rules.Num():Rules.Num()>1;
            Metal(BX,Mid-14,30,28);
            if (J<2) Chevron(BX+15,Mid,J?2.5f:-2.5f,Enabled?Paper:Rim);
            else
            {
                const L Color=Enabled?RGB(0xf69e92):Rim;
                Fill(BX+8,Mid-5,14,1.5,Color); Fill(BX+13,Mid-7,4,2,Color);
                Fill(BX+10,Mid-2,10,10,Color,1); Fill(BX+11.5,Mid-2,7,8,RGB(0x213d5c),1);
                Fill(BX+14,Mid,1.6,5,Color);
            }
            if (Enabled) Tap(BX-2,Mid-18,34,36,J==0?E::Up:J==1?E::Down:E::ConfirmRemove,I);
        }
        if (!Open)
        {
            const int Counts[]={int(R.Trigger.Id!=0),int(R.Modifier.Id!=0),(R.Conditions.Num()+1)/2,int(R.Target.Id!=0),R.Actions[0].Id ? R.Actions.Num() : 0};
            float MX=X+(UI.Folded?10:31);
            for(int T=0;T<5;++T)
            {
                if (!Counts[T]) continue;
                const bool Command=K(T)==K::Modifier && R.Modifier.Id==FAIRef::Command;
                const float MW=UI.Folded?117:Command?126:Counts[T]>1?84:60;
                const L Ink=Inks[T];
                Surface(MX,Y+42,MW,UI.Folded?40:24,FMath::Lerp(Body,Ink,.48f),Fills[T],Body,3);
                const float IconX=MX+(UI.Folded?34:6);
                Pic(Icons[T],IconX,Y+45,16);
                FString Tag=Labels[T];
                if (Command && !UI.Folded) Tag=R.CommandName;
                if(!UI.Folded && Counts[T]>1) Tag+=FString::Printf(TEXT(" ×%d"),Counts[T]);
                Label(Tag,Command&&!UI.Folded?MX+MW*.5f+10:IconX+(Tag.Len()>2?45:34),Y+53,MW-24,13,Ink);
                if (UI.Folded)
                {
                    const FAIRef& Sample=T==0?R.Trigger:T==1?R.Modifier:T==2?R.Conditions[0]:T==3?R.Target:R.Actions[0];
                    FString Detail=Counts[T]>1?FString::Printf(TEXT("%d 个%s"),Counts[T],Labels[T]):UI.Label(Book,K(T),Sample);
                    if (Counts[T]==1)
                    {
                        if (Command)
                            Detail=R.CommandName;
                        else if (K(T)==K::Action)
                            Detail=ActionName(R);
                        else if (K(T)==K::Target)
                        {
                            if (Sample.Id==3) Detail=TEXT("血量最低");
                            else if (Sample.Id==4) Detail=TEXT("血量最高");
                            else if (Sample.Id==9) Detail=TEXT("最近目标");
                            else if (Sample.Id==2) Detail=TEXT("保持选中");
                        }
                        else if (K(T)==K::Condition)
                        {
                            Detail.RemoveFromStart(TEXT("当"));
                            Detail.RemoveFromEnd(TEXT("时"));
                            Detail.ReplaceInline(TEXT("大于等于"),TEXT("≥"));
                            if (Sample.Id==25 && Sample.A==1) Detail=TEXT("射程内无目标");
                            if (Sample.Id==26 && Sample.A==1) Detail=TEXT("射程内有目标");
                            if (Sample.Id==21) Detail=ParamText(K::Condition,Sample,0,Sample.A)+TEXT("可释放");
                            if ((Sample.Id==27 || Sample.Id==28) && Sample.A==0 && Sample.B==1)
                                Detail=Sample.Id==27?TEXT("技能范围内无目标"):TEXT("技能范围内有目标");
                        }
                    }
                    if (Length(Detail,12)>MW-10) Detail=Detail.Left(7)+TEXT("…");
                    Label(Detail,MX+MW*.5,Y+72,MW-9,13,Paper);
                }
                MX+=MW+7;
            }
            Y+=Height+10;
            continue;
        }

        // Inline parameters preserve their indices in the instruction table.
        auto Block = [&](K Kind, int32 Slot, const FAIRef& Ref, float BX, float BY, float Limit)
        {
            const int T=int32(Kind), Code=UI.SlotKey(Kind,Slot);
            const bool Chosen=UI.Highlight && UI.Block==Kind && UI.Socket==Slot;
            constexpr float BH=37;
            if (!Ref.Id)
            {
                const float BW=Kind==K::Modifier?99:71;
                Surface(BX,BY,BW,BH,Chosen?Gold:Inks[T]*.48f,RGB(0x26496a),RGB(0x122940),5);
                Label(TEXT("+ ")+FString(Labels[T]),BX+BW/2,BY+BH/2,BW-8,14,Inks[T]);
                Tap(BX,BY,BW,BH,E::Socket,Code);
                return BW;
            }
            struct FPiece { FString Text; int32 Param; float Width; };
            TArray<FPiece,TInlineAllocator<5>> Pieces;
            FString Source=Phrase(Kind,Ref.Id);
            const bool Command=Kind==K::Modifier && Ref.Id==FAIRef::Command;
            if (IsSkill(Kind,Ref.Id))
            {
                Source.ReplaceInline(TEXT("技能{1}"),TEXT("{1}"));
                Source.ReplaceInline(TEXT("技能{}"),TEXT("{}"));
            }
            float Natural=0;
            auto Part=[&](FString Value,int32 Param)
            {
                if (Value.IsEmpty()) return;
                const float PW=Param<0?Length(Value,16.5f)+1:FMath::Max(42.f,Length(Value,15)+32);
                Pieces.Add({MoveTemp(Value),Param,PW});
                Natural+=PW;
            };
            int32 Pos=0;
            if (Command)
            {
                Part(R.CommandName,0);
                Source.Reset();
            }
            for (;;)
            {
                const int32 Start=Source.Find(TEXT("{"),ESearchCase::CaseSensitive,ESearchDir::FromStart,Pos);
                if (Start==INDEX_NONE)break;
                const int32 Stop=Source.Find(TEXT("}"),ESearchCase::CaseSensitive,ESearchDir::FromStart,Start+1);
                if (Stop==INDEX_NONE)break;
                Part(Source.Mid(Pos,Start-Pos),-1);
                const int32 N=Source[Start+1]==TEXT('2')?1:0;
                Part(ParamText(Kind,Ref,N,N?Ref.B:Ref.A),N);
                Pos=Stop+1;
            }
            Part(Source.Mid(Pos),-1);
            const float Gutter=31;
            const float BW=FMath::Min(Limit,Natural+80+Gutter);
            Surface(BX,BY,BW,BH,Chosen?Gold:Inks[T]*.68f,Fills[T]*1.4f,Fills[T]*.67f,8,Chosen?2.5f:1.4f);
            Tap(BX,BY,BW,BH,E::Socket,Code);
            Pic(Icons[T],BX+9,BY+8,21);
            Label(Command?TEXT("指令"):Labels[T],BX+46,BY+18,32,14,Inks[T]);
            Fill(BX+68,BY+10,1,17,Inks[T]*.42f);
            float Cursor=BX+78;
            const float Scale=FMath::Min(1.f,(BW-Gutter-78)/FMath::Max(1.f,Natural));
            for(const auto& Piece:Pieces)
            {
                const float PW=Piece.Width*Scale;
                if (Piece.Param<0)
                    Label(Piece.Text,Cursor+PW/2,BY+18,PW,16.5f*Scale,Cream);
                else
                {
                    const bool Missing=!Command && Piece.Text==TEXT("…");
                    Surface(Cursor+2,BY+6,PW-4,25,Missing?Gold:RGB(0xd5a867),Missing?Body:RGB(0xfff2bd),Missing?Deep:RGB(0xe8c490),13);
                    Label(Piece.Text,Cursor+PW*.5-4,BY+18,PW-16,15*Scale,Missing?Gold:Deep);
                    Chevron(Cursor+PW-11,BY+18,1.8f,Missing?Gold:RGB(0x624030));
                    Tap(Cursor,BY+1,PW,35,E::Pick,Code+128*Piece.Param);
                }
                Cursor+=PW;
            }
            Cross(BX+BW-15,BY+18,Inks[T]);
            Tap(BX+BW-29,BY+1,29,35,E::ClearSlot,Code);
            return BW;
        };
        const float Base=X+16;
        float BY=Y+64;
        const float TW=Block(K::Trigger,0,R.Trigger,Base,BY,282);
        Block(K::Modifier,0,R.Modifier,Base+TW+9,BY,300);
        BY+=46;
        const int N=(R.Conditions.Num()+1)/2;
        Fill(Base,BY,2,37+64*FMath::Max(0,N-1),RGB(0x4b83bf));
        if (!N) Block(K::Condition,0,{},Base+13,BY,120);
        for(int J=0;J<N;++J)
        {
            const float BW=Block(K::Condition,J*2,R.Conditions[J*2],Base+13,BY,505);
            if (J+1<N)
            {
                Surface(Base+45,BY+40,71,21,RGB(0xc7a55b),RGB(0x905531),RGB(0x5c341f),11);
                Label(R.Conditions[2*J+1].Id==FAIRef::And?TEXT("并且"):TEXT("或者"),Base+73,BY+50,42,13,Paper);
                Chevron(Base+101,BY+50,1.8f,Dim);
                Tap(Base+37,BY+37,90,27,E::Join,2*J+1);
                BY+=64;
            }
            else if (N<5) Block(K::Condition,R.Conditions.Num(),{},Base+22+BW,BY,100);
        }
        BY+=46;
        Block(K::Target,0,R.Target,Base,BY,590);
        for(int J=0;J<R.Actions.Num();++J)
        {
            BY+=46;
            float End=Base+Block(K::Action,J,R.Actions[J],Base,BY,446)+9;
            if (R.Actions.Num()>1)
                for (int D=0;D<2;++D)
                {
                    const bool On=D?J+1<R.Actions.Num():J>0;
                    Metal(End,BY+4,28,29);
                    Chevron(End+14,BY+18,D?2.5f:-2.5f,On?Paper:Rim);
                    if (On) Tap(End,BY,30,37,E::MoveAction,2*J+D);
                    End+=32;
                }
            if (R.Actions[J].Id && J==R.Actions.Num()-1 && J<3)
                Block(K::Action,J+1,{},End,BY,100);
        }
        Y+=Height+10;
    }
    EndList();
}
