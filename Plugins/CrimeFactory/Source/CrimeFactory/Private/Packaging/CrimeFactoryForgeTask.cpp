#include "Packaging/CrimeFactoryForgeTask.h"

#include "Async/Async.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Editor.h"
#include "Editor/CrimeFactory.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Misc/MonitoredProcess.h"
#include "OutputLogModule.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SHyperlink.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/INotificationWidget.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "CrimeFactoryForgeTask"

namespace
{
    class SForgeNotification final : public SCompoundWidget, public INotificationWidget
    {
    public:
        SLATE_BEGIN_ARGS(SForgeNotification) {}
        SLATE_END_ARGS()

        void Construct(const FArguments&, const FText& Name, TSharedPtr<FSlateDynamicImageBrush> Brush,
            TSharedRef<FSerializedUATProcess> Process)
        {
            Icon = MoveTemp(Brush);
            ModName = Name;
            ChildSlot.Padding(10)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)
                [
                    SNew(SBox).WidthOverride(48).HeightOverride(48)
                    [
                        SNew(SImage).Image(Icon ? Icon.Get() : FAppStyle::GetBrush("Icons.Plugin"))
                    ]
                ]
                + SHorizontalBox::Slot().AutoWidth()
                [
                    SNew(SBox).MinDesiredWidth(250)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()
                        [
                            SAssignNew(Title, STextBlock).Font(FAppStyle::GetFontStyle("HeadingExtraSmall"))
                            .Text(FText::Format(LOCTEXT("Forging", "Forging {0}"), ModName))
                        ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 7)
                        [
                            SNew(SBox).HeightOverride(6)
                            [
                                SAssignNew(Progress, SProgressBar).Percent(TOptional<float>())
                            ]
                        ]
                        + SVerticalBox::Slot().AutoHeight()
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center)
                            [
                                SNew(SHyperlink).Text(LOCTEXT("Log", "Show Output Log"))
                                .OnNavigate_Lambda([] { FOutputLogModule::Get().FocusOutputLog(); })
                            ]
                            + SHorizontalBox::Slot().AutoWidth()
                            [
                                SAssignNew(Cancel, SButton).Text(LOCTEXT("Cancel", "Cancel"))
                                .OnClicked_Lambda([this, Process]
                                {
                                    Cancel->SetEnabled(false);
                                    Process->Cancel(true);
                                    return FReply::Handled();
                                })
                            ]
                        ]
                    ]
                ]
            ];
        }

        TSharedRef<SWidget> AsWidget() override { return SharedThis(this); }
        void OnSetCompletionState(SNotificationItem::ECompletionState) override {}

        void Update(TOptional<float> Percent) { Progress->SetPercent(Percent); }

        void Finish(const FString& Result)
        {
            const bool bSuccess = Result == TEXT("Completed");
            if (GEditor && !IsEngineExitRequested())
            {
                GEditor->PlayEditorSound(bSuccess
                    ? TEXT("/Engine/EditorSounds/Notifications/CompileSuccess_Cue.CompileSuccess_Cue")
                    : TEXT("/Engine/EditorSounds/Notifications/CompileFailed_Cue.CompileFailed_Cue"));
            }
            const FText Format = bSuccess ? LOCTEXT("Done", "Forged {0}")
                : Result == TEXT("Canceled") ? LOCTEXT("Canceled", "Canceled forging {0}")
                : LOCTEXT("Failed", "Failed to forge {0}");
            Title->SetText(FText::Format(Format, ModName));
            Cancel->SetVisibility(EVisibility::Collapsed);
            if (bSuccess) Progress->SetPercent(1.f);
            else Progress->SetVisibility(EVisibility::Collapsed);
            if (auto Item = Notification.Pin())
            {
                Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
                Item->ExpireAndFadeout();
            }
        }

        TWeakPtr<SNotificationItem> Notification;

    private:
        FText ModName;
        TSharedPtr<FSlateDynamicImageBrush> Icon;
        TSharedPtr<STextBlock> Title;
        TSharedPtr<SProgressBar> Progress;
        TSharedPtr<SButton> Cancel;
    };
}

void StartCrimeFactoryForge(const FString& CommandLine, const FString& PluginName,
    TSharedPtr<FSlateDynamicImageBrush> Icon, int32 ModIndex, int32 ModCount,
    TFunction<void(FString, double)> OnFinished)
{
    if (!FPaths::FileExists(FSerializedUATProcess::GetUATPath()))
    {
        UE_LOG(LogCrimeFactory, Error, TEXT("Missing %s"), *FSerializedUATProcess::GetUATPath());
        OnFinished(TEXT("FailedToStart"), 0);
        return;
    }

    auto Process = MakeShared<FSerializedUATProcess>(CommandLine);
    FText DisplayName = FText::FromString(PluginName);
    if (ModCount > 1)
    {
        DisplayName = FText::Format(LOCTEXT("BatchModName", "{0} ({1}/{2})"), DisplayName, ModIndex, ModCount);
    }
    auto Widget = SNew(SForgeNotification, DisplayName, Icon, Process);
    FNotificationInfo Info{TSharedPtr<INotificationWidget>(Widget)};
    Info.bFireAndForget = false;
    Info.ExpireDuration = 2.f;
    auto Item = FSlateNotificationManager::Get().AddNotification(Info);
    Widget->Notification = Item;
    if (Item) Item->SetCompletionState(SNotificationItem::CS_Pending);

    // The serialized UAT queue uses raw pointers. Keep this task alive even if notifications are disabled.
    const FDelegateHandle Shutdown = FEditorDelegates::OnShutdownPostPackagesSaved.AddLambda(
        [Widget, Process] { Process->Cancel(true); });
    TWeakPtr<SForgeNotification> WeakWidget = Widget;
    auto Finish = [WeakWidget, Shutdown, OnFinished, Start = FPlatformTime::Seconds()](FString Result)
    {
        AsyncTask(ENamedThreads::GameThread, [WeakWidget, Shutdown, OnFinished, Result, Start]
        {
            if (auto View = WeakWidget.Pin()) View->Finish(Result);
            FEditorDelegates::OnShutdownPostPackagesSaved.Remove(Shutdown);
            OnFinished(Result, FPlatformTime::Seconds() - Start);
        });
    };
    Process->OnCompleted().BindLambda([Finish](int32 Code) { Finish(Code == 0 ? TEXT("Completed") : TEXT("Failed")); });
    Process->OnCanceled().BindLambda([Finish] { Finish(TEXT("Canceled")); });
    Process->OnLaunchFailed().BindLambda([Finish] { Finish(TEXT("FailedToStart")); });
    Process->OnOutput().BindLambda([WeakWidget, PluginName](FString Line)
    {
        UE_LOG(LogCrimeFactory, Display, TEXT("Forging %s: %s"), *PluginName, *Line);

        // Each cook pass reports its own changing total. Use marquee mode outside measured work.
        TOptional<float> Percent;
        int32 Cooked = 0, Total = 0;
        if (Line.Contains(TEXT("LogCook:")) && FParse::Value(*Line, TEXT("Cooked packages "), Cooked)
            && FParse::Value(*Line, TEXT("Total "), Total) && Total > 0)
        {
            Percent = FMath::Clamp(float(Cooked) / Total, 0.f, 1.f);
        }
        else if (!Line.Contains(TEXT("COOK COMMAND COMPLETED")) && !Line.Contains(TEXT("COOK COMMAND STARTED")))
        {
            return;
        }
        AsyncTask(ENamedThreads::GameThread, [WeakWidget, Percent]
        {
            if (auto View = WeakWidget.Pin()) View->Update(Percent);
        });
    });
    if (Process->Launch() && GEditor)
    {
        GEditor->PlayEditorSound(TEXT("/Engine/EditorSounds/Notifications/CompileStart_Cue.CompileStart_Cue"));
    }
}

#undef LOCTEXT_NAMESPACE
