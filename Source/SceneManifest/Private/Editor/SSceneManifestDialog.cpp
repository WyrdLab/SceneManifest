#include "Editor/SSceneManifestDialog.h"
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "PropertyCustomizationHelpers.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Styling/AppStyle.h"

#define LOCTEXT_NAMESPACE "SSceneManifestDialog"

void SSceneManifestDialog::Construct(const FArguments& InArgs)
{
	OnClosed = InArgs._OnClosed;
	SelectedConfig = InArgs._InitialConfig;

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(FMargin(12.0f))
		[
			SNew(SVerticalBox)

			// Title
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 0, 0, 8)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("DialogTitle", "Scene Manifest"))
				.Font(FAppStyle::GetFontStyle("HeadingExtraSmall"))
			]

			// Config picker section
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 4)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0, 0, 8, 0)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("ConfigLabel", "Config:"))
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(SObjectPropertyEntryBox)
					.AllowedClass(USceneManifestConfig::StaticClass())
					.ObjectPath(this, &SSceneManifestDialog::OnGetConfigPath)
					.OnObjectChanged(this, &SSceneManifestDialog::OnConfigSelected)
					.AllowClear(true)
					.DisplayUseSelected(true)
					.DisplayBrowse(true)
					.DisplayThumbnail(false)
				]
			]

			// Help text
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 2, 0, 8)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ConfigHelp", "Optional: Select a config asset for coordinate conversion and filtering"))
				.Font(FAppStyle::GetFontStyle("SmallText"))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]

			// Separator
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 4)
			[
				SNew(SSeparator)
			]

			// Export buttons
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 8, 0, 4)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ExportSection", "Export"))
				.Font(FAppStyle::GetFontStyle("SmallTextBold"))
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.Padding(0, 0, 4, 0)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.Text(LOCTEXT("ExportAll", "Export All"))
					.ToolTipText(LOCTEXT("ExportAllTooltip", "Export all actors in the level"))
					.OnClicked(this, &SSceneManifestDialog::OnExportAllClicked)
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.Padding(4, 0, 0, 0)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.Text(LOCTEXT("ExportSelected", "Export Selected"))
					.ToolTipText(LOCTEXT("ExportSelectedTooltip", "Export only selected actors"))
					.OnClicked(this, &SSceneManifestDialog::OnExportSelectedClicked)
				]
			]

			// Import button
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 12, 0, 4)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ImportSection", "Import"))
				.Font(FAppStyle::GetFontStyle("SmallTextBold"))
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 2)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.Text(LOCTEXT("Import", "Import from File..."))
				.ToolTipText(LOCTEXT("ImportTooltip", "Import actors from a manifest JSON file"))
				.OnClicked(this, &SSceneManifestDialog::OnImportClicked)
			]

			// Close button
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 16, 0, 0)
			.HAlign(HAlign_Right)
			[
				SNew(SButton)
				.Text(LOCTEXT("Close", "Close"))
				.OnClicked(this, &SSceneManifestDialog::OnCloseClicked)
			]
		]
	];
}

FString SSceneManifestDialog::OnGetConfigPath() const
{
	if (SelectedConfig.IsValid())
	{
		return SelectedConfig->GetPathName();
	}
	return FString();
}

void SSceneManifestDialog::OnConfigSelected(const FAssetData& AssetData)
{
	if (AssetData.IsValid())
	{
		SelectedConfig = Cast<USceneManifestConfig>(AssetData.GetAsset());
	}
	else
	{
		SelectedConfig = nullptr;
	}
}

USceneManifestConfig* SSceneManifestDialog::GetConfig() const
{
	return SelectedConfig.Get();
}

void SSceneManifestDialog::SelectConfig(USceneManifestConfig* Config)
{
	if (Config)
	{
		SelectedConfig = Config;
	}
}

FReply SSceneManifestDialog::OnExportAllClicked()
{
	UE_LOG(LogTemp, Log, TEXT("SceneManifest: Export All clicked"));

	USceneManifestConfig* Config = GetConfig();
	FManifestExportResult Result = USceneManifestLibrary::ExportAllToManifest(Config, TEXT(""));

	if (Result.bSuccess)
	{
		FText Message = FText::Format(
			LOCTEXT("ExportSuccessAll", "Exported {0} entries to:\n{1}"),
			FText::AsNumber(Result.ExportedCount),
			FText::FromString(FPaths::GetCleanFilename(Result.OutputPath)));
		ShowResultNotification(Message, true);
	}
	else if (Result.Messages.Num() > 0)
	{
		// Only show error if there's an actual error message (not just cancelled)
		FText Message = FText::FromString(Result.Messages[0]);
		ShowResultNotification(Message, false);
	}

	return FReply::Handled();
}

FReply SSceneManifestDialog::OnExportSelectedClicked()
{
	UE_LOG(LogTemp, Log, TEXT("SceneManifest: Export Selected clicked"));

	USceneManifestConfig* Config = GetConfig();
	FManifestExportResult Result = USceneManifestLibrary::ExportSelectedToManifest(Config, TEXT(""));

	if (Result.bSuccess)
	{
		FText Message = FText::Format(
			LOCTEXT("ExportSuccessSelected", "Exported {0} entries to:\n{1}"),
			FText::AsNumber(Result.ExportedCount),
			FText::FromString(FPaths::GetCleanFilename(Result.OutputPath)));
		ShowResultNotification(Message, true);
	}
	else if (Result.Messages.Num() > 0)
	{
		FText Message = FText::FromString(Result.Messages[0]);
		ShowResultNotification(Message, false);
	}

	return FReply::Handled();
}

FReply SSceneManifestDialog::OnImportClicked()
{
	UE_LOG(LogTemp, Log, TEXT("SceneManifest: Import clicked"));

	USceneManifestConfig* Config = GetConfig();
	FManifestImportResult Result = USceneManifestLibrary::ImportFromManifest(Config, TEXT(""));

	if (Result.bSuccess)
	{
		FText Message = FText::Format(
			LOCTEXT("ImportSuccess", "Imported {0} actors from:\n{1}"),
			FText::AsNumber(Result.SpawnedCount),
			FText::FromString(FPaths::GetCleanFilename(Result.SourcePath)));
		ShowResultNotification(Message, true);
	}
	else if (Result.Messages.Num() > 0)
	{
		FText Message = FText::FromString(Result.Messages[0]);
		ShowResultNotification(Message, false);
	}

	return FReply::Handled();
}

FReply SSceneManifestDialog::OnCloseClicked()
{
	CloseDialog();
	return FReply::Handled();
}

void SSceneManifestDialog::CloseDialog()
{
	TSharedPtr<SWindow> Window = FSlateApplication::Get().FindWidgetWindow(AsShared());
	if (Window.IsValid())
	{
		Window->RequestDestroyWindow();
	}
	OnClosed.ExecuteIfBound();
}

void SSceneManifestDialog::ShowResultNotification(const FText& Message, bool bSuccess)
{
	FNotificationInfo Info(Message);
	Info.ExpireDuration = 5.0f;
	Info.bUseLargeFont = false;
	Info.bUseSuccessFailIcons = true;
	Info.Image = bSuccess 
		? FAppStyle::GetBrush("NotificationList.SuccessImage")
		: FAppStyle::GetBrush("NotificationList.FailImage");

	FSlateNotificationManager::Get().AddNotification(Info);
}

#undef LOCTEXT_NAMESPACE
