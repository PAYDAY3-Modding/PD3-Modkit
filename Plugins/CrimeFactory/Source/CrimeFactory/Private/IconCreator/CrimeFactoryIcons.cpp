#include "IconCreator/CrimeFactoryIcons.h"
#include "IconCreator/SCrimeFactoryItemIcons.h"
#include "ContentBrowserMenuContexts.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#define LOCTEXT_NAMESPACE "CrimeFactoryIcons"

namespace CrimeFactoryIcons
{
    static TWeakPtr<SCrimeFactoryItemIcons> ActivePanel;
    void Register()
    {
        FGlobalTabmanager::Get()
            ->RegisterNomadTabSpawner(TabId, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&) {
                                          auto Panel = SNew(SCrimeFactoryItemIcons);
                                          ActivePanel = Panel;
                                          return SNew(SDockTab).TabRole(ETabRole::NomadTab)[Panel];
                                      }))
            .SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.Texture2D"))
            .SetDisplayName(LOCTEXT("Title", "Item Icon Creator"))
            .SetMenuType(ETabSpawnerMenuType::Hidden);
        FToolMenuOwnerScoped Owner(&ActivePanel);
        auto* Menu = UToolMenus::Get()->ExtendMenu("ContentBrowser.AssetContextMenu");
        Menu->AddDynamicSection(
            "CrimeFactoryIcons", FNewToolMenuDelegate::CreateLambda([](UToolMenu* Context) {
                auto* Data = Context->FindContext<UContentBrowserAssetContextMenuContext>();
                if (!Data || Data->SelectedAssets.IsEmpty())
                {
                    return;
                }
                auto& Section = Context->AddSection("CrimeFactoryIconActions", LOCTEXT("Group", "CrimeFactory"));
                for (bool Generate : {false, true})
                {
                    Section.AddMenuEntry(
                        Generate ? "GenerateItemIcon" : "OpenItemIcon",
                        Generate ? LOCTEXT("Generate", "Generate Item Icon")
                                 : LOCTEXT("Open", "Open in Item Icon Creator"),
                        LOCTEXT("Tip", "Use the selection in Item Icon Creator"), FSlateIcon(),
                        FUIAction(FExecuteAction::CreateLambda([Items = Data->SelectedAssets, Generate] {
                            FGlobalTabmanager::Get()->TryInvokeTab(TabId);
                            if (auto Panel = ActivePanel.Pin())
                            {
                                Panel->Open(Items, Generate);
                            }
                        })));
                }
            }));
    }

    void Unregister()
    {
        UToolMenus::UnregisterOwner(&ActivePanel);
        if (auto Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(TabId))
        {
            Tab->RequestCloseTab();
        }
        FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabId);
        ActivePanel.Reset();
    }
}
#undef LOCTEXT_NAMESPACE
