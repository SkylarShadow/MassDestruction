#include "Modules/ModuleManager.h"

#include "Core/MassRuntimeSettings.h"
#include "MassRuntimeTagCatalogGenerator.h"
#include "CookOnTheSide/CookOnTheFlyServer.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "IDetailCustomization.h"
#include "Misc/MessageDialog.h"
#include "PropertyEditorModule.h"
#include "UObject/ICookInfo.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"

DEFINE_LOG_CATEGORY_STATIC(LogMassRuntimeTagsEditor, Log, All);

namespace
{
    void ShowReport(const FString& Report, const TArray<FGameplayTag>* ProposedTags = nullptr)
    {
        TSharedRef<SWindow> Window = SNew(SWindow)
            .Title(FText::FromString(ProposedTags ? TEXT("Generate Runtime Tags — review changes") : TEXT("Validate Runtime Tags")))
            .ClientSize(FVector2D(900, 650)).SupportsMaximize(true).SupportsMinimize(false);
        TSharedRef<SVerticalBox> Contents = SNew(SVerticalBox);
        Contents->AddSlot().FillHeight(1).Padding(8)
        [ SNew(SMultiLineEditableTextBox).IsReadOnly(true).Text(FText::FromString(Report)) ];
        if (ProposedTags)
        {
            const TArray<FGameplayTag> Tags = *ProposedTags;
            const TWeakPtr<SWindow> WeakWindow = Window;
            Contents->AddSlot().AutoHeight().Padding(8)
            [ SNew(SButton).Text(FText::FromString(TEXT("Apply to DefaultGame.ini")))
                .OnClicked_Lambda([Tags, WeakWindow]()
                {
                    UMassRuntimeSettings* Settings = GetMutableDefault<UMassRuntimeSettings>();
                    const TArray<FGameplayTag> Previous = Settings->RuntimeTags;
                    Settings->RuntimeTags = Tags;
                    if (!Settings->TryUpdateDefaultConfigFile())
                    {
                        Settings->RuntimeTags = Previous;
                        FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(TEXT("Could not save DefaultGame.ini. Check file permissions/source control. Runtime Tags were restored.")));
                        return FReply::Handled();
                    }
                    Settings->PostEditChange();
                    if (const TSharedPtr<SWindow> Pinned = WeakWindow.Pin()) { Pinned->RequestDestroyWindow(); }
                    return FReply::Handled();
                }) ];
        }
        Contents->AddSlot().AutoHeight().Padding(8)
        [ SNew(SButton).Text(FText::FromString(ProposedTags ? TEXT("Cancel") : TEXT("Close")))
            .OnClicked_Lambda([WeakWindow = TWeakPtr<SWindow>(Window)]()
            {
                if (const TSharedPtr<SWindow> Pinned = WeakWindow.Pin()) { Pinned->RequestDestroyWindow(); }
                return FReply::Handled();
            }) ];
        Window->SetContent(Contents);
        FSlateApplication::Get().AddModalWindow(Window, FSlateApplication::Get().GetActiveTopLevelWindow());
    }

    class FMassRuntimeSettingsDetails : public IDetailCustomization
    {
    public:
        static TSharedRef<IDetailCustomization> MakeInstance() { return MakeShared<FMassRuntimeSettingsDetails>(); }

        virtual void CustomizeDetails(IDetailLayoutBuilder& Builder) override
        {
            IDetailCategoryBuilder& Category = Builder.EditCategory(TEXT("Massbility|Tags"));
            Category.AddCustomRow(FText::FromString(TEXT("Generate Validate Bit Index Sources")))
            .WholeRowContent()
            [ SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(4)
                [ SNew(SButton).Text(FText::FromString(TEXT("Generate...")))
                    .ToolTipText(FText::FromString(TEXT("Scan all project Massbility assets, including soft-referenced assets. Review before replacing Runtime Tags.")))
                    .IsEnabled_Lambda([] { return GEditor && !GEditor->PlayWorld; })
                    .OnClicked_Lambda([]
                    {
                        const FMassRuntimeTagScan Scan = FMassRuntimeTagCatalogGenerator::Scan();
                        TArray<FGameplayTag> Tags;
                        FString Report;
                        const bool bSuccess = FMassRuntimeTagCatalogGenerator::Generate(*GetDefault<UMassRuntimeSettings>(), Scan, Tags, Report);
                        ShowReport(Report, bSuccess ? &Tags : nullptr);
                        return FReply::Handled();
                    }) ]
                + SHorizontalBox::Slot().AutoWidth().Padding(4)
                [ SNew(SButton).Text(FText::FromString(TEXT("Validate / Inspect Bits")))
                    .OnClicked_Lambda([]
                    {
                        FString Report;
                        FMassRuntimeTagCatalogGenerator::Validate(*GetDefault<UMassRuntimeSettings>(), FMassRuntimeTagCatalogGenerator::Scan(), Report);
                        ShowReport(Report);
                        return FReply::Handled();
                    }) ]
            ];
        }
    };
}

class FMassbilityEditorModule : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"))
            .RegisterCustomClassLayout(UMassRuntimeSettings::StaticClass()->GetFName(),
                FOnGetDetailCustomizationInstance::CreateStatic(&FMassRuntimeSettingsDetails::MakeInstance));
        FEditorDelegates::PreBeginPIE.AddRaw(this, &FMassbilityEditorModule::ValidatePIE);
        UE::Cook::FDelegates::CookStarted.AddRaw(this, &FMassbilityEditorModule::ValidateCook);
    }

    virtual void ShutdownModule() override
    {
        FEditorDelegates::PreBeginPIE.RemoveAll(this);
        UE::Cook::FDelegates::CookStarted.RemoveAll(this);
        if (FPropertyEditorModule* Module = FModuleManager::GetModulePtr<FPropertyEditorModule>(TEXT("PropertyEditor")))
        {
            Module->UnregisterCustomClassLayout(UMassRuntimeSettings::StaticClass()->GetFName());
        }
    }

private:
    void ValidatePIE(bool)
    {
        FString Report;
        UMassRuntimeSettings::bEditorRuntimeTagValidationFailed =
            !FMassRuntimeTagCatalogGenerator::Validate(*GetDefault<UMassRuntimeSettings>(), FMassRuntimeTagCatalogGenerator::Scan(), Report);
        if (UMassRuntimeSettings::bEditorRuntimeTagValidationFailed)
        {
            UE_LOG(LogMassRuntimeTagsEditor, Error, TEXT("%s"), *Report);
            // Runtime initialization and first-use mask compilation also reject invalid settings/assets.
            ShowReport(Report);
        }
    }

    void ValidateCook(UE::Cook::ICookInfo& CookInfo)
    {
        FString Report;
        if (!FMassRuntimeTagCatalogGenerator::Validate(*GetDefault<UMassRuntimeSettings>(), FMassRuntimeTagCatalogGenerator::Scan(), Report))
        {
            // Commandlet error accounting makes the cook fail; stop the by-the-book session as well.
            UE_LOG(LogMassRuntimeTagsEditor, Error, TEXT("Massbility cook validation failed. Generate/adjust Runtime Tags in Project Settings.\n%s"), *Report);
            static_cast<UCookOnTheFlyServer&>(CookInfo).QueueCancelCookByTheBook();
        }
    }
};

IMPLEMENT_MODULE(FMassbilityEditorModule, MassbilityEditor)
