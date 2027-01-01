#include "RenderScreensCommandlet.h"

#include "Core/FactoryPlan.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/UserInterfaceSettings.h"
#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "ImageUtils.h"
#include "Interfaces/ISlateRHIRendererModule.h"
#include "RenderingThread.h"
#include "Resources/FGItemDescriptor.h"
#include "Slate/WidgetRenderer.h"
#include "TextureCompiler.h"
#include "TextureResource.h"
#include "Ui/ArchitectHud.h"
#include "Ui/ArchitectMenu.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SOverlay.h"

DEFINE_LOG_CATEGORY_STATIC(LogArchitectPreview, Log, All);

using namespace FactoryArchitect;
using namespace ArchitectUi;

namespace
{
struct FItem
{
	const TCHAR* Path;
	const TCHAR* Name;
	int32 Needed;
	int32 Owned;
};

struct FGrades
{
	int32 Nodes;
	int32 Miner;
	int32 Belt;
};

FSupplyRow SupplyRow(const TCHAR* Raw, std::initializer_list<FGrades> Cells)
{
	FSupplyRow Row{FText::FromString(Raw)};
	for (const FGrades& Cell : Cells)
	{
		Row.Cells.Add({FText::FromString(FString::Printf(TEXT("%d곳 · Mk.%d"), Cell.Nodes, Cell.Miner)), FText::FromString(FString::Printf(TEXT("벨트 Mk.%d"), Cell.Belt))});
	}
	return Row;
}

UTexture2D* LoadIcon(const TCHAR* Path)
{
	const FString Folder(Path);
	UClass* Class = LoadClass<UFGItemDescriptor>(nullptr, *FString::Printf(TEXT("/Game/FactoryGame/Resource/%s.%s_C"), *Folder, *FPaths::GetBaseFilename(Folder)));
	UTexture2D* Icon = Class != nullptr ? UFGItemDescriptor::GetSmallIcon(Class) : nullptr;
	if (Icon != nullptr)
	{
		Icon->AddToRoot();
		Icon->SetForceMipLevelsToBeResident(30.0f);
		FTextureCompilingManager::Get().FinishCompilation({Icon});
	}
	else
	{
		UE_LOG(LogArchitectPreview, Warning, TEXT("PREVIEW icon %s MISSING"), Path);
	}
	return Icon;
}

FMenuState SampleMenu()
{
	FMenuState State;
	State.Products = {
		{FText::FromString(TEXT("철판")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("철봉")), LoadIcon(TEXT("Parts/IronRod/Desc_IronRod"))},
		{FText::FromString(TEXT("나사")), LoadIcon(TEXT("Parts/IronScrew/Desc_IronScrew"))},
		{FText::FromString(TEXT("구리판")), LoadIcon(TEXT("Parts/CopperSheet/Desc_CopperSheet"))},
		{FText::FromString(TEXT("전선")), LoadIcon(TEXT("Parts/Wire/Desc_Wire"))},
		{FText::FromString(TEXT("케이블")), LoadIcon(TEXT("Parts/Cable/Desc_Cable"))},
		{FText::FromString(TEXT("콘크리트")), LoadIcon(TEXT("Parts/Cement/Desc_Cement"))},
		{FText::FromString(TEXT("보강된 철판")), LoadIcon(TEXT("Parts/IronPlateReinforced/Desc_IronPlateReinforced"))},
		{FText::FromString(TEXT("회전자")), LoadIcon(TEXT("Parts/Rotor/Desc_Rotor"))},
		{FText::FromString(TEXT("고속 전선")), LoadIcon(TEXT("Parts/HighSpeedWire/Desc_HighSpeedWire"))},
		{FText::FromString(TEXT("석영 수정")), LoadIcon(TEXT("Parts/QuartzCrystal/Desc_QuartzCrystal"))},
		{FText::FromString(TEXT("이산화규소")), LoadIcon(TEXT("Parts/Silica/Desc_Silica"))},
		{FText::FromString(TEXT("모듈식 프레임")), LoadIcon(TEXT("Parts/ModularFrame/Desc_ModularFrame"))},
		{FText::FromString(TEXT("강철 빔")), LoadIcon(TEXT("Parts/SteelPlate/Desc_SteelPlate"))},
		{FText::FromString(TEXT("강철 파이프")), LoadIcon(TEXT("Parts/SteelPipe/Desc_SteelPipe"))},
		{FText::FromString(TEXT("고정자")), LoadIcon(TEXT("Parts/Stator/Desc_Stator"))},
		{FText::FromString(TEXT("모터")), LoadIcon(TEXT("Parts/Motor/Desc_Motor"))},
		{FText::FromString(TEXT("지능형 도금판")), LoadIcon(TEXT("Parts/SpaceElevatorParts/Desc_SpaceElevatorPart_1"))},
		{FText::FromString(TEXT("다용도 골조")), LoadIcon(TEXT("Parts/SpaceElevatorParts/Desc_SpaceElevatorPart_2"))},
		{FText::FromString(TEXT("자동 배선기")), LoadIcon(TEXT("Parts/SpaceElevatorParts/Desc_SpaceElevatorPart_3"))},
		{FText::FromString(TEXT("석탄 발전")), nullptr},
		{FText::FromString(TEXT("강화 산업용 빔")), LoadIcon(TEXT("Parts/SteelPlateReinforced/Desc_SteelPlateReinforced"))},
		{FText::FromString(TEXT("회로 기판")), LoadIcon(TEXT("Parts/CircuitBoard/Desc_CircuitBoard"))},
		{FText::FromString(TEXT("AI 제한기")), LoadIcon(TEXT("Parts/CircuitBoardHighSpeed/Desc_CircuitBoardHighSpeed"))},
		{FText::FromString(TEXT("고중량 모듈식 골조")), LoadIcon(TEXT("Parts/ModularFrameHeavy/Desc_ModularFrameHeavy"))},
		{FText::FromString(TEXT("컴퓨터")), LoadIcon(TEXT("Parts/Computer/Desc_Computer"))},
		{FText::FromString(TEXT("모듈 엔진")), LoadIcon(TEXT("Parts/SpaceElevatorParts/Desc_SpaceElevatorPart_4"))},
		{FText::FromString(TEXT("적응형 제어 장치")), LoadIcon(TEXT("Parts/SpaceElevatorParts/Desc_SpaceElevatorPart_5"))},
		{FText::FromString(TEXT("어셈블리 지휘 시스템")), LoadIcon(TEXT("Parts/SpaceElevatorParts/Desc_SpaceElevatorPart_7"))},
		{FText::FromString(TEXT("자기장 발생기")), LoadIcon(TEXT("Parts/SpaceElevatorParts/Desc_SpaceElevatorPart_6"))},
		{FText::FromString(TEXT("열 추진 로켓")), LoadIcon(TEXT("Parts/SpaceElevatorParts/Desc_SpaceElevatorPart_8"))},
		{FText::FromString(TEXT("전자기 제어봉")), LoadIcon(TEXT("Parts/ElectromagneticControlRod/Desc_ElectromagneticControlRod"))},
		{FText::FromString(TEXT("고속 커넥터")), LoadIcon(TEXT("Parts/HighSpeedConnector/Desc_HighSpeedConnector"))},
		{FText::FromString(TEXT("슈퍼컴퓨터")), LoadIcon(TEXT("Parts/ComputerSuper/Desc_ComputerSuper"))},
		{FText::FromString(TEXT("무선 제어 장치")), LoadIcon(TEXT("Parts/ModularFrameLightweight/Desc_ModularFrameLightweight"))},
		{FText::FromString(TEXT("터보 모터")), LoadIcon(TEXT("Parts/MotorLightweight/Desc_MotorLightweight"))},
		{FText::FromString(TEXT("구리 분말")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("알루미늄 주괴")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("알루미늄 케이스")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("알클래드 알루미늄 판")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("방열판")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("빈 통")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("빈 가스통")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("흑색 화약")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("수정 발진기")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("압력 변환 큐브")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("재생 S.A.M.")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("S.A.M. 변동기")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("픽사이트 삼각판")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("특이점 셀")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("탄도 워프 드라이브")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("우라늄 연료봉")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 플루토늄 전지")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("플루토늄 연료봉")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("핵 파스타")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("생화학 조형기")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("융합된 모듈식 골조")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("냉각 시스템")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("고무")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("플라스틱")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("알루미늄 조각")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("배터리")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 우라늄 전지")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("비분열성 우라늄")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("중첩 발진기")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("신경 양자 처리기")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("인공지능 확장 서버")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("다이아몬드")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("암흑 물질 수정")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("플루토늄 펠릿")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("연료 발전")), nullptr},
		{FText::FromString(TEXT("석유 코크스")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("폴리머 수지")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("무연 화약")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("소총 터보 탄약")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("동력 조각")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("외계 동력 매트릭스")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("픽소니움 연료봉")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("압축 석탄")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("직물")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("소총 탄약")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("소총 추적 탄약")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("스턴 철근")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("파편 철근")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("노벨리스크")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("가스 노벨리스크")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("펄스 노벨리스크")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("집속 노벨리스크")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("가스 필터")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("아이오딘이 주입된 필터")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("폭발형 철근")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("핵 노벨리스크")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("고체 바이오 연료")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("철제 철근")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("시간 수정")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("픽사이트 주괴")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("원자력 발전")), nullptr},
		{FText::FromString(TEXT("철 주괴")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("구리 주괴")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("강철 주괴")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("카테리움 주괴")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("철 광석")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("구리 광석")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("카테리움 광석")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("석탄")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("석회석")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("석영 원석")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("황")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("보크사이트")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("우라늄")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("휴대용 채굴기")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("픽소니움")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("연료")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("중유 잔여물")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("알루미나 용액")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("황산")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("질산")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("액체 바이오 연료")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("터보 연료")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("로켓 연료")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("이온화 연료")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("암흑 물질 잔여물")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("들뜬 광자 물질")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("질소 가스")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 물")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 원유")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 중유 잔여물")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 연료")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 액체 바이오 연료")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 터보 연료")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 알루미나 용액")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 황산")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 질산")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 질소 가스")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 로켓 연료")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("포장된 이온화 연료")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("물")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("원유")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("바이오매스")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("외계 단백질")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("외계 DNA 캡슐")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate"))},
		{FText::FromString(TEXT("바이오매스 발전")), nullptr},
	};
	State.Storages = {{FText::FromString(TEXT("저장 컨테이너")), nullptr}, {FText::FromString(TEXT("산업용 저장 컨테이너")), nullptr}};
	State.Raw = FText::FromString(TEXT("철 광석"));
	State.PerMinute = 60;
	State.PerLine = 20;
	State.SupplyPurities = {FText::FromString(TEXT("순도 낮음")), FText::FromString(TEXT("순도 보통")), FText::FromString(TEXT("순도 높음"))};
	State.Supplies = {SupplyRow(TEXT("철 광석"), {{2, 2, 1}, {1, 2, 2}, {1, 1, 2}})};
	State.Lines = 3;
	State.MaxLines = 8;
	State.StyleLocked = {false, false, false, false};
	State.WidthTiles = 4;
	State.DepthTiles = 5;
	State.HeightMeters = 16;
	State.Smelters = 3;
	State.Constructors = 3;
	State.MaxPerMinute = 60;
	State.OrePerMinute = 90;
	State.Belts = {2, 1};
	State.Megawatts = 32;
	State.bPiers = true;
	State.bCanopy = true;
	State.bSign = true;
	const FItem Items[] = {
		{TEXT("Parts/Cement/Desc_Cement"), TEXT("콘크리트"), 214, 1250},
		{TEXT("Parts/IronPlate/Desc_IronPlate"), TEXT("철판"), 96, 420},
		{TEXT("Parts/IronRod/Desc_IronRod"), TEXT("철 막대"), 33, 200},
		{TEXT("Parts/Cable/Desc_Cable"), TEXT("케이블"), 48, 180},
		{TEXT("Parts/IronPlateReinforced/Desc_IronPlateReinforced"), TEXT("강화 철판"), 6, 40},
		{TEXT("Parts/Wire/Desc_Wire"), TEXT("전선"), 91, 600},
		{TEXT("Parts/HighSpeedWire/Desc_HighSpeedWire"), TEXT("퀵와이어"), 200, 340},
		{TEXT("Parts/SteelPlate/Desc_SteelPlate"), TEXT("강철 빔"), 24, 110},
		{TEXT("Parts/QuartzCrystal/Desc_QuartzCrystal"), TEXT("석영 결정"), 10, 52},
	};
	for (const FItem& Item : Items)
	{
		State.Materials.Add({FText::FromString(Item.Name), LoadIcon(Item.Path), Item.Needed, Item.Owned});
	}
	return State;
}
}

int32 URenderScreensCommandlet::Main(const FString& Params)
{
	FString Folder;
	if (!FParse::Value(*Params, TEXT("Out="), Folder))
	{
		UE_LOG(LogArchitectPreview, Error, TEXT("PREVIEW -Out= is missing"));
		return 1;
	}
	if (!FSlateApplication::IsInitialized())
	{
		FSlateApplication::Create();
		const TSharedRef<FSlateRenderer> Renderer = FModuleManager::Get().LoadModuleChecked<ISlateRHIRendererModule>("SlateRHIRenderer").CreateSlateRHIRenderer();
		FSlateApplication::Get().InitializeRenderer(Renderer);
	}

	FString Only;
	FParse::Value(*Params, TEXT("Only="), Only, false);
	TArray<FString> Wanted;
	Only.ParseIntoArray(Wanted, TEXT(","));
	const auto IsWanted = [&](const FString& Name) { return Wanted.IsEmpty() || Wanted.ContainsByPredicate([&](const FString& Part) { return Name.Contains(Part); }); };

	int32 Failures = 0;
	int32 Drawn = 0;
	const TSharedRef<FTheme> Theme = MakeShared<FTheme>();
	const auto Save = [&](const FString& Name, const TSharedRef<SWidget>& Widget, FIntPoint Size) {
		if (!IsWanted(Name))
		{
			return;
		}
		++Drawn;
		const float Scale = GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(Size);
		const TSharedRef<SWidget> Scene = SNew(SOverlay)
			// 게임 화면 대신 밝은 들판과 비슷한 색을 깐다.
			+ SOverlay::Slot()[SNew(SImage).Image(&Theme->Solid).ColorAndOpacity(Color::Rgb(0x8C9A7A))]
			+ SOverlay::Slot()[Widget];
		UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>();
		Target->AddToRoot();
		Target->InitCustomFormat(Size.X, Size.Y, PF_B8G8R8A8, true);
		Target->UpdateResourceImmediate(true);
		FWidgetRenderer* Renderer = new FWidgetRenderer(true);
		// 글꼴과 배치가 자리잡도록 두 번 그린다.
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			Renderer->DrawWidget(Target, Scene, Scale, FVector2D(Size), 0.1f);
			FlushRenderingCommands();
		}
		FImage Image;
		const bool bRead = FImageUtils::GetRenderTargetImage(Target, Image);
		// 렌더러가 이미 화면용 색으로 바꿔 그렸다.
		Image.GammaSpace = EGammaSpace::sRGB;
		const bool bSaved = bRead && FImageUtils::SaveImageByExtension(*(Folder / Name + TEXT(".png")), Image);
		UE_LOG(LogArchitectPreview, Display, TEXT("PREVIEW %s %dx%d scale=%.2f %s"), *Name, Size.X, Size.Y, Scale, bSaved ? TEXT("OK") : TEXT("FAILED"));
		Failures += bSaved ? 0 : 1;
		BeginCleanup(Renderer);
		Target->RemoveFromRoot();
	};

	FMenuActions Actions;
	const auto Menu = [&](const FMenuState& State) { return SNew(SArchitectMenu, Theme, State, Actions); };
	// 고른 것을 바꾼 바로 다음 프레임이 자리잡은 뒤와 다르면 화면이 깜빡인다.
	const auto Change = [&](const FString& Name, const FMenuState& From, const FMenuState& To) {
		if (!IsWanted(Name))
		{
			return;
		}
		++Drawn;
		const FIntPoint Size(1920, 1080);
		const TSharedRef<SArchitectMenu> Widget = SNew(SArchitectMenu, Theme, From, Actions);
		const TSharedRef<SWidget> Scene = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(&Theme->Solid).ColorAndOpacity(Color::Rgb(0x8C9A7A))]
			+ SOverlay::Slot()[Widget];
		UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>();
		Target->AddToRoot();
		Target->InitCustomFormat(Size.X, Size.Y, PF_B8G8R8A8, true);
		Target->UpdateResourceImmediate(true);
		FWidgetRenderer* Renderer = new FWidgetRenderer(true);
		const auto Draw = [&](int32 Passes) {
			for (int32 Pass = 0; Pass < Passes; ++Pass)
			{
				Renderer->DrawWidget(Target, Scene, 1.0f, FVector2D(Size), 0.1f);
				FlushRenderingCommands();
			}
			FImage Image;
			FImageUtils::GetRenderTargetImage(Target, Image);
			Image.GammaSpace = EGammaSpace::sRGB;
			return Image;
		};
		// 글꼴은 처음 쓰일 때 채워진다 → 다음 화면의 글자를 미리 한 번 그린다.
		Widget->Show(To);
		Draw(3);
		Widget->Show(From);
		Draw(3);
		Widget->Show(To);
		const FImage First = Draw(1);
		const FImage Settled = Draw(3);
		// 엔진은 내용의 길이를 그리는 중에 재므로 스크롤 막대만 한 프레임 늦다 → 두 막대의 자리는 비교하지 않는다.
		const auto IsBar = [&Size](int64 X) {
			const float FromPanel = X - (Size.X - ArchitectUi::PanelWidth) / 2;
			const auto IsNear = [FromPanel](float Edge) { return FromPanel >= Edge - 16.0f && FromPanel < Edge - 4.0f; };
			return IsNear(ArchitectUi::ChoicesWidth) || IsNear(ArchitectUi::PanelWidth);
		};
		int64 Moved = 0;
		const TArrayView64<const FColor> Before = First.AsBGRA8();
		const TArrayView64<const FColor> After = Settled.AsBGRA8();
		for (int64 Index = 0; Index < FMath::Min(Before.Num(), After.Num()); ++Index)
		{
			Moved += Before[Index] == After[Index] || IsBar(Index % Size.X) ? 0 : 1;
		}
		const bool bSteady = Before.Num() == int64(Size.X) * Size.Y && Before.Num() == After.Num() && Moved == 0;
		FImageUtils::SaveImageByExtension(*(Folder / Name + TEXT("_first.png")), First);
		FImageUtils::SaveImageByExtension(*(Folder / Name + TEXT("_settled.png")), Settled);
		UE_LOG(LogArchitectPreview, Display, TEXT("PREVIEW %s moves %lld pixels after the first frame %s"), *Name, Moved, bSteady ? TEXT("OK") : TEXT("FAILED"));
		Failures += bSteady ? 0 : 1;
		BeginCleanup(Renderer);
		Target->RemoveFromRoot();
	};
	const FIntPoint Full(1920, 1080);
	const FMenuState Sample = SampleMenu();
	Save(TEXT("menu_ready"), Menu(Sample), Full);
	Save(TEXT("menu_ready_720"), Menu(Sample), FIntPoint(1280, 720));
	{
		FMenuState Early = Sample;
		Early.Supplies.Reset();
		Early.SupplyNote = FText::FromString(TEXT("채굴기를 해제하면 원료를 캘 광맥의 수를 알려 드립니다. (허브 업그레이드 5)"));
		Save(TEXT("menu_supply_locked_720"), Menu(Early), FIntPoint(1280, 720));
	}
	Save(TEXT("menu_ready_1440"), Menu(Sample), FIntPoint(2560, 1440));
	Save(TEXT("menu_ready_2160"), Menu(Sample), FIntPoint(3840, 2160));

	FMenuState Short = Sample;
	Short.Product = 2;
	Short.Style = 1;
	Short.Shape = 3;
	Short.WidthTiles = 9;
	Short.Lines = 8;
	Short.PerMinute = 320;
	Short.StyleLocked = {false, true, true, false};
	Short.Materials[3].Owned = 12;
	Short.Materials[0].Owned = 0;
	Short.Materials[0].Needed = 12450;
	Short.Notes = {FText::FromString(TEXT("창문 재료가 부족해 기본 벽으로 짓습니다.")), FText::FromString(TEXT("해제하지 않아 창고 부품으로 대신합니다: 솟을지붕용 경사 지붕 (1 m), 강철 삼각형 벽 (1 m), 강철 프레임 창문 벽, 컨베이어 구멍 벽 (AWESOME 상점: 금속 지붕 자재, FICSIT 지붕, 금속 벽 자재, 경사로 벽 모음, 창문 벽, 컨베이어 벽)")), FText::FromString(TEXT("해제하지 않아 빠지는 장식: 품목 간판 (AWESOME 상점: 디스플레이 표지판 모음)")), FText::FromString(TEXT("재료가 부족해 빠지는 장식: 앞뒤 기둥, 천장 조명"))};
	Short.bPiers = false;
	Short.bSign = false;
	Save(TEXT("menu_short"), Menu(Short), Full);
	Save(TEXT("menu_short_720"), Menu(Short), FIntPoint(1280, 720));

	FMenuState Fresh = Sample;
	Fresh.Lines = 2;
	Fresh.PerMinute = Fresh.MaxPerMinute = 40;
	Fresh.OrePerMinute = 60;
	Fresh.Style = 1;
	Fresh.Shape = 1;
	Fresh.Interior = Fresh.Entrance = 1;
	Fresh.LockedRecipes = 6;
	Fresh.StyleLocked = {true, true, true, true, true};
	Fresh.bPiers = Fresh.bCanopy = Fresh.bSign = false;
	Fresh.Boosts = {{1, FText::FromString(TEXT("철판")), nullptr, false, FText::GetEmpty(), FText::GetEmpty()}};
	Fresh.bBoostLocked = true;
	Fresh.Supplies = {SupplyRow(TEXT("철 광석"), {{2, 1, 1}, {1, 1, 1}, {1, 1, 1}})};
	Fresh.Materials = {{FText::FromString(TEXT("철봉")), nullptr, 16, 0}, {FText::FromString(TEXT("철판")), nullptr, 120, 0}, {FText::FromString(TEXT("케이블")), nullptr, 20, 0}, {FText::FromString(TEXT("전선")), nullptr, 32, 0}, {FText::FromString(TEXT("콘크리트")), nullptr, 100, 0}};
	Fresh.Notes = {FText::FromString(TEXT("해제하지 않아 창고 부품으로 대신합니다: 기본 벽 (4m) (AWESOME 상점: 금속 벽 자재)")), FText::FromString(TEXT("해제하지 않아 빠지는 건물 부품: 토대 (1m), 단일 창문, 컨베이어 벽 x1, 지붕 (1m) (AWESOME 상점: 콘크리트 토대 자재, 창문 벽, 컨베이어 벽, FICSIT 지붕)")), FText::FromString(TEXT("해제하지 않아 빠지는 장식: 앞뒤 기둥, 입구 지붕, 품목 간판, 천장 조명, 외벽, 통로 바닥, 난간, 2층 통로, 자동문, 컨테이너, 입출구 간판 (AWESOME 상점: 금속 기둥 세트, FICSIT 지붕, 디스플레이 표지판 모음, 실내 조명, 구조물용 빔 팩, 아스팔트 토대 자재, 현대식 난간, 현대식 캣워크, 게이트, 콘크리트 토대 자재, 라벨 표지판 모음)"))};
	Save(TEXT("menu_early"), Menu(Fresh), Full);
	Save(TEXT("menu_early_720"), Menu(Fresh), FIntPoint(1280, 720));
	FMenuState Restyled = Fresh;
	Restyled.Style = 2;
	Restyled.Shape = 3;
	Change(TEXT("change_style"), Fresh, Restyled);
	Change(TEXT("change_notes"), Short, Fresh);

	FMenuState Recipes = Sample;
	const auto Card = [](int32 Recipe, const TCHAR* Name, const TCHAR* Rate, const TCHAR* Raw) { return FRecipeCard{Recipe, FText::FromString(Name), FText::FromString(Rate), FText::FromString(Raw)}; };
	Recipes.LockedRecipes = 3;
	Save(TEXT("menu_recipes_locked"), Menu(Recipes), Full);
	Recipes.Recipes = {
		{FText::FromString(TEXT("철 주괴")), LoadIcon(TEXT("Parts/IronIngot/Desc_IronIngot")), 1, {Card(0, TEXT("철 주괴"), TEXT("한 줄에 분당 20개"), TEXT("철광석 30개")), Card(1, TEXT("대체: 철합금 주괴"), TEXT("한 줄에 분당 20개"), TEXT("철광석 16개, 구리 광석 4개")), Card(2, TEXT("대체: 기초 철 주괴"), TEXT("해제 필요: 주조소"), TEXT(""))}},
		{FText::FromString(TEXT("철판")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate")), 3, {Card(3, TEXT("철판"), TEXT("한 줄에 분당 20개"), TEXT("철광석 16개, 구리 광석 4개")), Card(4, TEXT("대체: 플라스틱으로 코팅된 두꺼운 철판"), TEXT("한 줄에 분당 75개"), TEXT("철 주괴 37.5개, 압축된 석유 코크스 112.5개"))}},
	};
	Recipes.SecondRaw = FText::FromString(TEXT("구리 광석"));
	Recipes.SecondOrePerMinute = 12;
	Save(TEXT("menu_recipes"), Menu(Recipes), Full);
	Save(TEXT("menu_recipes_720"), Menu(Recipes), FIntPoint(1280, 720));

	FMenuState Boost = Sample;
	Boost.Boosts = {
		{1, FText::FromString(TEXT("철판")), LoadIcon(TEXT("Parts/IronPlate/Desc_IronPlate")), true, FText::FromString(TEXT("소머슬룹 2개")), FText::FromString(TEXT("원료 분당 60개, 전력 40 MW"))},
		{0, FText::FromString(TEXT("철 주괴")), LoadIcon(TEXT("Parts/IronIngot/Desc_IronIngot")), false, FText::FromString(TEXT("소머슬룹 2개")), FText::FromString(TEXT("원료 분당 30개, 전력 64 MW"))},
	};
	Boost.BoostOwned = FText::FromString(TEXT("가진 소머슬룹 1개"));
	Boost.Notes = {FText::FromString(TEXT("소머슬룹 1개가 모자라 증폭하지 않습니다. 최대 생산은 분당 80개입니다."))};
	Save(TEXT("menu_boost"), Menu(Boost), Full);
	Save(TEXT("menu_boost_720"), Menu(Boost), FIntPoint(1280, 720));
	Boost.bBoostLocked = true;
	Boost.Notes.Reset();
	Save(TEXT("menu_boost_locked"), Menu(Boost), Full);

	FMenuState Swapped = Recipes;
	Swapped.Recipes[1].Chosen = 4;
	Swapped.Notes = Fresh.Notes;
	Change(TEXT("change_recipe"), Recipes, Swapped);

	FMenuState Locked = Sample;
	Locked.Product = 1;
	Locked.Products[1].bLocked = true;
	Locked.Lines = 0;
	Locked.Blocked = FText::FromString(TEXT("먼저 해제해야 합니다: 컨베이어 분배기 (마일스톤 1단계: 물류)"));
	Save(TEXT("menu_locked"), Menu(Locked), Full);
	Locked.Product = 0;
	Locked.Products[7].bLocked = true;
	Locked.Storeys = 2;
	Locked.StoreyMeters = 12;
	Locked.WidthTiles = 0;
	Locked.HeightMeters = 0;
	Locked.bPiers = Locked.bCanopy = Locked.bSign = false;
	Locked.Blocked = FText::FromString(TEXT("먼저 해제해야 합니다: 컨베이어 리프트 Mk.1 (마일스톤 1단계: 물류)"));
	Save(TEXT("menu_locked_storeys"), Menu(Locked), Full);
	Save(TEXT("menu_locked_storeys_720"), Menu(Locked), FIntPoint(1280, 720));

	FMenuState Road = Sample;
	Road.Page = EMenuPage::Road;
	Road.RoadMaterials = {Sample.Materials[0], Sample.Materials[1]};
	Save(TEXT("menu_road"), Menu(Road), Full);
	Save(TEXT("menu_road_720"), Menu(Road), FIntPoint(1280, 720));
	for (const int32 Design : {1, 2, 3, 4, 5})
	{
		Road.Road.Design = Design;
		Save(*FString::Printf(TEXT("menu_road_design%d_720"), Design), Menu(Road), FIntPoint(1280, 720));
	}
	Road.Road = {3, true, true, true, 5};
	Save(TEXT("menu_road_wide_design"), Menu(Road), Full);
	Road.Road = {2, false, true, true, 0, true};
	Save(TEXT("menu_road_lanes"), Menu(Road), Full);
	Save(TEXT("menu_road_lanes_720"), Menu(Road), FIntPoint(1280, 720));
	Road.Road = {3, true, true, true, 3};
	Road.DesignLocked = {false, false, false, true, true, true};
	Road.DesignNote = FText::FromString(TEXT("H 빔 (AWESOME 상점: 빔 확장 패키지) 부품을 해제하지 않아 트러스 다리 없이 짓습니다."));
	Road.bAsphaltLocked = true;
	Road.bBarrierLocked = true;
	Road.RoadBlocked = FText::FromString(TEXT("먼저 해제해야 합니다: 토대 (1m) (AWESOME 상점: 아스팔트 토대 자재)"));
	Save(TEXT("menu_road_locked_720"), Menu(Road), FIntPoint(1280, 720));
	FMenuState Paved = Sample;
	Paved.Page = EMenuPage::Road;
	Paved.RoadMaterials = Road.RoadMaterials;
	Change(TEXT("change_road"), Paved, Road);

	FMenuState Rail = Sample;
	Rail.Page = EMenuPage::Rail;
	Rail.RoadMaterials = {Sample.Materials[0], Sample.Materials[1]};
	Save(TEXT("menu_rail"), Menu(Rail), Full);
	Rail.Rail = {true, true, 5};
	Save(TEXT("menu_rail_double_720"), Menu(Rail), FIntPoint(1280, 720));
	Rail.Rail = {true, true, 0, 0, false, true};
	Save(TEXT("menu_rail_raised"), Menu(Rail), Full);
	Save(TEXT("menu_rail_raised_720"), Menu(Rail), FIntPoint(1280, 720));
	Rail.Rail = {true, false, 1, 12};
	Save(TEXT("menu_rail_signal"), Menu(Rail), Full);
	Rail.Rail = {true, false, 1, 12, true};
	Save(TEXT("menu_rail_loop"), Menu(Rail), Full);
	Save(TEXT("menu_rail_loop_720"), Menu(Rail), FIntPoint(1280, 720));
	Rail.Rail = {true, false, 2, 24};
	Rail.bSignalLocked = true;
	Rail.DesignNote = FText::FromString(TEXT("유리 지붕 길의 구조물에 막혀 신호 없이 짓습니다."));
	Save(TEXT("menu_rail_signal_locked_720"), Menu(Rail), FIntPoint(1280, 720));
	Rail.DesignNote = FText();
	Rail.bRailLocked = true;
	Rail.RoadMaterials.Reset();
	Rail.RoadBlocked = FText::FromString(TEXT("먼저 해제해야 합니다: 철도 (마일스톤 6단계: 모노레일 열차 기술)"));
	Save(TEXT("menu_rail_locked_720"), Menu(Rail), FIntPoint(1280, 720));

	FMenuState Dock = Sample;
	Dock.Page = EMenuPage::Dock;
	Dock.RoadMaterials = {Sample.Materials[0], Sample.Materials[1]};
	Save(TEXT("menu_dock"), Menu(Dock), Full);
	Dock.Dock.Rail = {4, true};
	Save(TEXT("menu_dock_long_720"), Menu(Dock), FIntPoint(1280, 720));
	Dock.Dock.Trucks = true;
	Dock.Dock.Yard = {3, true};
	Save(TEXT("menu_yard_long_720"), Menu(Dock), FIntPoint(1280, 720));
	Dock.Dock.Rail = {1, false};
	Dock.Dock.Yard = {1, false};
	Save(TEXT("menu_yard"), Menu(Dock), Full);
	Dock.Dock.Rail.Hall = Dock.Dock.Yard.Hall = {true, 2, 0, false, 2};
	Dock.HallLocked = {false, false, true, false, false, false};
	Dock.DesignNote = FText::FromString(TEXT("해제하지 않아 창고 부품으로 대신합니다: 유리 지붕\n해제하지 않아 빠지는 건물 부품: 채색 보"));
	Save(TEXT("menu_yard_hall"), Menu(Dock), Full);
	Dock.Dock.Trucks = false;
	Save(TEXT("menu_dock_hall_720"), Menu(Dock), FIntPoint(1280, 720));
	Dock.Dock.Rail.Cars = 3;
	Dock.Dock.Rail.Hall.Shape = 11;
	Dock.Dock.Rail.Hall.Facade = 3;
	Save(TEXT("menu_dock_landmark"), Menu(Dock), Full);
	Dock.Dock.Rail.Hall = Dock.Dock.Yard.Hall = {true, 1, 6, true};
	Save(TEXT("menu_dock_shed_720"), Menu(Dock), FIntPoint(1280, 720));
	Dock.Dock.Trucks = true;
	Save(TEXT("menu_yard_shed"), Menu(Dock), Full);
	Dock.Dock.Rail.Fluid = Dock.Dock.Yard.Fluid = true;
	Save(TEXT("menu_yard_fluid_720"), Menu(Dock), FIntPoint(1280, 720));
	Dock.Dock.Trucks = false;
	Dock.Dock.Rail = {1, false};
	Dock.Dock.Yard = {1, false};
	Dock.HallLocked.Reset();
	Dock.DesignNote = FText();
	Dock.Dock.Rail.Fluid = true;
	Dock.bFluidDockLocked = true;
	Save(TEXT("menu_dock_fluid"), Menu(Dock), Full);
	Dock.bFluidDockLocked = Dock.Dock.Rail.Fluid = false;
	Dock.bAsphaltLocked = true;
	Dock.RoadMaterials.Reset();
	Dock.RoadBlocked = FText::FromString(TEXT("먼저 해제해야 합니다: 열차 정류장 (마일스톤 6단계: 모노레일 열차 기술)"));
	Save(TEXT("menu_dock_locked_720"), Menu(Dock), FIntPoint(1280, 720));
	Dock.Dock.Trucks = true;
	Dock.bYardLocked = true;
	Dock.RoadBlocked = FText::FromString(TEXT("먼저 해제해야 합니다: 트럭 정류장 (마일스톤 3단계: 차량 운송)"));
	Save(TEXT("menu_yard_locked_720"), Menu(Dock), FIntPoint(1280, 720));

	FMenuState Mine = Sample;
	Mine.Page = EMenuPage::Mine;
	Mine.RoadMaterials = {Sample.Materials[0], Sample.Materials[1]};
	const auto Told = [](const TCHAR* Line) { return FText::FromString(Line); };
	Mine.MinePurities = {Told(TEXT("순도 낮음")), Told(TEXT("순도 보통")), Told(TEXT("순도 높음"))};
	Mine.Miners = {
		{Told(TEXT("채굴기 Mk.1")), false, {Told(TEXT("분당 30")), Told(TEXT("분당 60")), Told(TEXT("분당 120"))}},
		{Told(TEXT("채굴기 Mk.2")), false, {Told(TEXT("분당 60")), Told(TEXT("분당 120")), Told(TEXT("분당 240"))}},
		{Told(TEXT("채굴기 Mk.3")), true, {Told(TEXT("분당 120")), Told(TEXT("분당 240")), Told(TEXT("분당 480"))}}};
	Save(TEXT("menu_mine"), Menu(Mine), Full);
	Save(TEXT("menu_mine_720"), Menu(Mine), FIntPoint(1280, 720));
	Mine.Miners[0].bLocked = Mine.Miners[1].bLocked = true;
	Mine.DesignNote = Told(TEXT("광맥을 이으려면 먼저 해제해야 합니다: 채굴기 (허브 업그레이드 5)"));
	Save(TEXT("menu_mine_locked_720"), Menu(Mine), FIntPoint(1280, 720));

	FMenuState Planned = Sample;
	Planned.Page = EMenuPage::Plan;
	Planned.Plan.Blocked = Told(TEXT("먼저 목표를 담아 주세요."));
	Save(TEXT("menu_plan_empty_720"), Menu(Planned), FIntPoint(1280, 720));
	Planned.Plan.Goals = {{40, Told(TEXT("어댑티브 컨트롤 유닛")), LoadIcon(TEXT("Parts/ComputerSuper/Desc_ComputerSuper")), 1250.5}, {23, Told(TEXT("컴퓨터")), LoadIcon(TEXT("Parts/ComputerSuper/Desc_ComputerSuper")), 5.0}};
	const TCHAR* Needed[] = {TEXT("어댑티브 컨트롤 유닛"), TEXT("컴퓨터"), TEXT("자동 배선기"), TEXT("고중량 모듈식 골조"), TEXT("회로 기판"), TEXT("모듈식 골조"), TEXT("고정자"), TEXT("케이블"), TEXT("포장된 산업용 빔"), TEXT("강철 파이프"), TEXT("강화 철판"), TEXT("플라스틱"), TEXT("구리판"), TEXT("나사"), TEXT("철봉")};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Needed); ++Index)
	{
		const double Need = 12.5 * (Index + 1) * (Index + 1);
		Planned.Plan.Rows.Add({Index, Told(Needed[Index]), Sample.Products[Index].Icon, Index == 7 ? 0 : 1 + Index * 2, Need, Need * 1.1, Index == 7 ? Need : 0.0, Index == 3 ? Need * 1.1 : Index == 4 ? 60.0 : 0.0, Index == 11 ? 1250.0 : 0.0});
	}
	Planned.Plan.Picked = 3;
	Planned.Plan.PickedFacts = Told(TEXT("한 채에 분당 5개 · 2층 · 330 MW"));
	Planned.Plan.Factories = 210;
	Planned.Plan.Megawatts = 12345.6;
	Planned.Plan.Outside = {
		{Told(TEXT("철광석")), LoadIcon(TEXT("RawResources/OreIron/Desc_OreIron")), Told(TEXT("분당 4812.5개")), Told(TEXT("광맥"))},
		{Told(TEXT("원유")), LoadIcon(TEXT("RawResources/CrudeOil/Desc_LiquidOil")), Told(TEXT("분당 1350 m³")), Told(TEXT("파이프"))},
		{Told(TEXT("물")), LoadIcon(TEXT("RawResources/CrudeOil/Desc_LiquidOil")), Told(TEXT("분당 600 m³")), Told(TEXT("물 추출기"))},
		{Told(TEXT("알루미늄 케이스")), LoadIcon(TEXT("Parts/SteelPlate/Desc_SteelPlate")), Told(TEXT("분당 30개")), Told(TEXT("해제 필요 · 7단계 보크사이트 정제")), true}};
	Planned.Plan.Byproducts = {{Told(TEXT("중유 잔여물")), LoadIcon(TEXT("RawResources/CrudeOil/Desc_LiquidOil")), Told(TEXT("분당 450 m³")), Told(TEXT("재료로 다시 씀 1250.5 · 남으면 빼내기"))}, {Told(TEXT("폴리머 수지")), LoadIcon(TEXT("RawResources/CrudeOil/Desc_LiquidOil")), Told(TEXT("분당 60개")), Told(TEXT("빼내기"))}};
	Planned.Plan.Materials = Sample.Materials;
	Planned.Plan.Blocked = FText::GetEmpty();
	Save(TEXT("menu_plan_720"), Menu(Planned), FIntPoint(1280, 720));
	FMenuState Powered = Planned;
	const int32 PlantItem = static_cast<int32>(FactoryArchitect::Product::FuelPower);
	Powered.Plan.Goals.Add({PlantItem, Told(TEXT("연료 발전 (MW)")), Sample.Products[0].Icon, 10000.0});
	Powered.Plan.Rows.Insert({PlantItem, Told(TEXT("연료 발전 (MW)")), Sample.Products[0].Icon, 20, 10000.0, 10000.0, 0.0, 2500.0, 0.0}, 0);
	Powered.Plan.Picked = 0;
	Powered.Plan.PickedFacts = Told(TEXT("한 채에 500 MW"));
	Powered.Plan.Generated = 10000.0;
	Powered.Plan.bMeetsPower = true;
	Powered.Plan.Plant = PlantItem;
	Save(TEXT("menu_plan_power_720"), Menu(Powered), FIntPoint(1280, 720));
	Powered.Plan.PowerNote = Told(TEXT("연료를 만드는 전력이 너무 커서 발전소를 늘려도 전력이 맞지 않습니다. 목록에서 발전소의 연료를 바꾸거나 다른 발전소를 골라 주세요."));
	Save(TEXT("menu_plan_short_720"), Menu(Powered), FIntPoint(1280, 720));
	Planned.Plan.bPinned = Planned.Plan.bSavesRaw = true;
	Planned.Plan.Recipes = Recipes.Recipes;
	Save(TEXT("menu_plan_picked"), Menu(Planned), Full);
	Save(TEXT("menu_plan_picked_720"), Menu(Planned), FIntPoint(1280, 720));
	FMenuState Unpicked = Planned;
	Unpicked.Plan.Picked = INDEX_NONE;
	Change(TEXT("change_plan"), Unpicked, Planned);
	Change(TEXT("change_page"), Sample, Planned);

	FMenuState Concrete = Sample;
	Concrete.Product = 6;
	Concrete.Products[3].bLocked = true;
	Concrete.Products[5].bLocked = true;
	Concrete.Raw = FText::FromString(TEXT("석회석"));
	Concrete.PerLine = 15;
	Concrete.PerMinute = 45;
	Concrete.MaxPerMinute = 45;
	Concrete.OrePerMinute = 135;
	Concrete.Belts = {3, 1};
	Concrete.Smelters = 0;
	Concrete.DepthTiles = 4;
	Concrete.Notes = {FText::FromString(TEXT("해제하지 않아 빠지는 장식: 입구 지붕")), FText::FromString(TEXT("재료가 부족해 빠지는 장식: 천장 조명"))};
	Save(TEXT("menu_products"), Menu(Concrete), Full);
	Save(TEXT("menu_products_720"), Menu(Concrete), FIntPoint(1280, 720));
	FMenuState Fluid = Concrete;
	Fluid.Product = static_cast<int32>(Product::LiquidFuel);
	Fluid.Raw = Told(TEXT("원유"));
	Fluid.PerLine = 40;
	Fluid.PerMinute = Fluid.MaxPerMinute = 80;
	Fluid.FluidsPerMinute = 120;
	Fluid.RawKinds = Fluid.FluidKinds = 1;
	Fluid.Belts = OutsideBelts();
	Fluid.Belts.Product = Fluid.Belts.Water = Fluid.Belts.FluidOut = 2;
	Fluid.Constructors = 0;
	Fluid.Refineries = 2;
	Fluid.Megawatts = 60;
	Fluid.Notes = {Told(TEXT("파이프: 원유(분당 120 m³).")), Told(TEXT("뒤쪽 벨트 2개로 폴리머 수지(분당 60개)도 나옵니다. 빼내지 않으면 기계가 멈춥니다."))};
	Save(TEXT("menu_fluid_720"), Menu(Fluid), FIntPoint(1280, 720));
	Fluid.Product = static_cast<int32>(Product::PhotonicMatter);
	Fluid.Raw = FText();
	Fluid.RawKinds = Fluid.FluidKinds = 0;
	Fluid.PerLine = Fluid.PerMinute = Fluid.MaxPerMinute = 200;
	Fluid.Lines = 1;
	Fluid.Belts.Product = Fluid.Belts.Water = 0;
	Fluid.Belts.FluidOut = 1;
	Fluid.Refineries = 0;
	Fluid.Converters = 1;
	Fluid.Notes.Reset();
	Save(TEXT("menu_rawless_720"), Menu(Fluid), FIntPoint(1280, 720));
	// 카테고리마다 하나씩.
	for (const Product Item : {Product::IronOre, Product::IronIngot, Product::PackagedWater, Product::PackagedNitrogen, Product::Silica, Product::HeavyFrame, Product::Supercomputer, Product::RadioControlUnit, Product::ThermalRocket, Product::HeatSink, Product::BallisticWarpDrive, Product::CoalPower, Product::UraniumRod, Product::GasFilter, Product::HomingAmmo, Product::PulseNobelisk, Product::FicsiteIngot})
	{
		FMenuState Grouped = Concrete;
		Grouped.Product = static_cast<int32>(Item);
		Save(FString::Printf(TEXT("menu_group_%d_720"), Grouped.Product), Menu(Grouped), FIntPoint(1280, 720));
	}
	{
		const TSharedRef<SArchitectMenu> Browsed = Menu(Concrete);
		Browsed->OpenGroup(4);
		Save(TEXT("menu_group_other_720"), Browsed, FIntPoint(1280, 720));
	}

	FMenuState Assembled = Concrete;
	Assembled.Product = 7;
	Assembled.Raw = Sample.Raw;
	Assembled.PerLine = 10.0 / 3.0;
	Assembled.PerMinute = 20.0 / 3.0;
	Assembled.Lines = 2;
	Assembled.MaxLines = 4;
	Assembled.MaxPerMinute = 20.0 / 3.0;
	Assembled.OrePerMinute = 80;
	Assembled.Belts = {2, 1};
	Assembled.Smelters = 4;
	Assembled.Constructors = 6;
	Assembled.Assemblers = 2;
	Assembled.Megawatts = 70;
	Assembled.WidthTiles = 5;
	Assembled.DepthTiles = 9;
	Save(TEXT("menu_assembled"), Menu(Assembled), Full);
	Save(TEXT("menu_assembled_720"), Menu(Assembled), FIntPoint(1280, 720));

	FMenuState Elevator = Assembled;
	Elevator.Product = 17;
	Elevator.Supplies.Reset();
	Elevator.Raw = FText::FromString(TEXT("보강된 철판"));
	Elevator.SecondRaw = FText::FromString(TEXT("회전자"));
	Elevator.PerLine = 2;
	Elevator.PerMinute = Elevator.MaxPerMinute = 8;
	Elevator.Lines = 4;
	Elevator.OrePerMinute = Elevator.SecondOrePerMinute = 8;
	Elevator.Belts = {4, 1, 4};
	Elevator.Smelters = Elevator.Constructors = 0;
	Elevator.Assemblers = 4;
	Elevator.Megawatts = 60;
	Elevator.WidthTiles = 9;
	Elevator.DepthTiles = 4;
	Elevator.Notes = {FText::FromString(TEXT("앞에서 볼 때 왼쪽부터 보강된 철판, 회전자 순서로 번갈아 이어 주세요.")), FText::FromString(TEXT("우주 엘리베이터에 500개 더 필요합니다. 최대 생산으로 약 1시간 3분 걸립니다."))};
	Save(TEXT("menu_elevator"), Menu(Elevator), Full);
	Save(TEXT("menu_elevator_720"), Menu(Elevator), FIntPoint(1280, 720));

	FMenuState Control = Elevator;
	Control.Product = 27;
	Control.Raw = FText::FromString(TEXT("자동 배선기"));
	Control.SecondRaw = FText::FromString(TEXT("회로 기판"));
	Control.RawKinds = 4;
	Control.RawsPerMinute = 78;
	Control.PerLine = 1;
	Control.PerMinute = Control.MaxPerMinute = 6;
	Control.Lines = 6;
	Control.MaxLines = 2;
	Control.Storeys = 3;
	Control.StoreyMeters = 20;
	Control.TopMeters = 16;
	Control.HeightMeters = 60;
	Control.Belts = {6, 3, 6};
	Control.Assemblers = 0;
	Control.Manufacturers = 6;
	Control.Megawatts = 330;
	Control.WidthTiles = 10;
	Control.DepthTiles = 7;
	Control.Notes = {FText::FromString(TEXT("앞에서 볼 때 왼쪽부터 자동 배선기 3개(분당 30개), 회로 기판 3개(분당 30개), 고중량 모듈식 골조 3개(분당 6개), 컴퓨터 3개(분당 12개)씩 번갈아 이어 주세요.")), FText::FromString(TEXT("우주 엘리베이터에 100개 더 필요합니다. 최대 생산으로 약 17분 걸립니다."))};
	Control.LockedRecipes = 0;
	Control.Recipes = {{FText::FromString(TEXT("고중량 모듈식 골조")), LoadIcon(TEXT("Parts/ModularFrameHeavy/Desc_ModularFrameHeavy")), 1, {Card(0, TEXT("고중량 모듈식 골조"), TEXT("한 줄에 분당 0.5개"), TEXT("모듈식 골조 2.5개, 강철 파이프 10개, 포장된 산업용 빔 2.5개, 나사 60개")), Card(1, TEXT("대체: 포장된 고중량 골조"), TEXT("한 줄에 분당 2.8개"), TEXT("모듈식 골조 7.5개, 포장된 산업용 빔 9.4개, 강철 파이프 33.8개, 콘크리트 20.6개"))}}};
	Control.Feeders = {
		{25, FText::FromString(TEXT("자동 배선기")), LoadIcon(TEXT("Parts/ComputerSuper/Desc_ComputerSuper")), 30.0, 1},
		{26, FText::FromString(TEXT("회로 기판")), LoadIcon(TEXT("Parts/ComputerSuper/Desc_ComputerSuper")), 30.0, 2},
		{22, FText::FromString(TEXT("고중량 모듈식 골조")), LoadIcon(TEXT("Parts/ModularFrameHeavy/Desc_ModularFrameHeavy")), 6.0, 12},
		{23, FText::FromString(TEXT("컴퓨터")), LoadIcon(TEXT("Parts/ComputerSuper/Desc_ComputerSuper")), 12.0, 0},
	};
	Control.FeederOf = FText::FromString(TEXT("어셈블리 지휘 시스템"));
	Save(TEXT("menu_manufactured"), Menu(Control), Full);
	Save(TEXT("menu_manufactured_720"), Menu(Control), FIntPoint(1280, 720));
	FMenuState Pasta = Control;
	Pasta.Product = static_cast<int32>(Product::NuclearPasta);
	Pasta.Raw = FText::FromString(TEXT("구리 분말"));
	Pasta.SecondRaw = FText::FromString(TEXT("압력 변환 큐브"));
	Pasta.RawKinds = 2;
	Pasta.PerLine = Pasta.PerMinute = Pasta.MaxPerMinute = 0.5;
	Pasta.OrePerMinute = 100;
	Pasta.SecondOrePerMinute = 0.5;
	Pasta.Lines = Pasta.MaxLines = Pasta.Storeys = Pasta.MaxStoreys = 1;
	Pasta.TopMeters = Pasta.StoreyMeters = 36;
	Pasta.HeightMeters = 40;
	Pasta.Belts = {1, 1, 1};
	Pasta.Manufacturers = 0;
	Pasta.Accelerators = 1;
	Pasta.Megawatts = 1500;
	Pasta.WidthTiles = 6;
	Pasta.DepthTiles = 5;
	Pasta.Recipes.Reset();
	Pasta.Notes = {FText::FromString(TEXT("앞에서 볼 때 왼쪽부터 구리 분말, 압력 변환 큐브 순서로 이어 주세요."))};
	Save(TEXT("menu_accelerated"), Menu(Pasta), Full);
	Save(TEXT("menu_accelerated_720"), Menu(Pasta), FIntPoint(1280, 720));
	FMenuState Crystal = Pasta;
	Crystal.Product = static_cast<int32>(Product::DarkMatterCrystal);
	Crystal.Raw = FText::FromString(TEXT("다이아몬드"));
	Crystal.SecondRaw = FText::FromString(TEXT("암흑 물질 잔여물"));
	Crystal.FluidKinds = 1;
	Crystal.PerLine = Crystal.PerMinute = Crystal.MaxPerMinute = 30;
	Crystal.RawsPerMinute = 30;
	Crystal.FluidsPerMinute = 150;
	Crystal.Belts = {1, 1, 0, 1};
	Crystal.Notes = {FText::FromString(TEXT("벨트: 다이아몬드(분당 30개). 파이프: 암흑 물질 잔여물(분당 150 m³)."))};
	Save(TEXT("menu_crystal_720"), Menu(Crystal), FIntPoint(1280, 720));
	FMenuState Refined = Crystal;
	Refined.Product = static_cast<int32>(Product::IronPlate);
	Refined.Raw = FText::FromString(TEXT("철 광석"));
	Refined.SecondRaw = FText::FromString(TEXT("물"));
	Refined.Accelerators = 0;
	Refined.Refineries = Refined.Constructors = Refined.Lines = 4;
	Refined.PerLine = 20;
	Refined.PerMinute = Refined.MaxPerMinute = 80;
	Refined.RawsPerMinute = 64.6;
	Refined.FluidsPerMinute = 36.9;
	Refined.Megawatts = 136;
	Refined.Belts = {4, 2, 0, 4};
	Refined.WidthTiles = 9;
	Refined.DepthTiles = 7;
	Refined.TopMeters = Refined.StoreyMeters = Refined.HeightMeters = 24;
	Refined.Notes = {FText::FromString(TEXT("벨트: 철 광석(분당 64.6개). 파이프: 물(분당 36.9 m³)."))};
	Save(TEXT("menu_refined_720"), Menu(Refined), FIntPoint(1280, 720));
	FMenuState Cooling = Pasta;
	Cooling.Product = static_cast<int32>(Product::CoolingSystem);
	Cooling.Raw = FText::FromString(TEXT("방열판"));
	Cooling.SecondRaw = FText::FromString(TEXT("고무"));
	Cooling.RawKinds = 4;
	Cooling.FluidKinds = 2;
	Cooling.PerLine = 6;
	Cooling.PerMinute = Cooling.MaxPerMinute = 24;
	Cooling.RawsPerMinute = 96;
	Cooling.FluidsPerMinute = 720;
	Cooling.Lines = Cooling.MaxLines = 4;
	Cooling.TopMeters = Cooling.StoreyMeters = 16;
	Cooling.HeightMeters = 20;
	Cooling.Belts = {4, 4, 4, 8};
	Cooling.Accelerators = 0;
	Cooling.Blenders = 4;
	Cooling.Megawatts = 300;
	Cooling.Notes = {FText::FromString(TEXT("앞에서 볼 때 왼쪽부터 순서대로 번갈아 이어 주세요. 벨트: 방열판(분당 48개), 고무(분당 48개). 파이프: 물(분당 120 m³), 질소 가스(분당 600 m³)."))};
	Save(TEXT("menu_piped"), Menu(Cooling), Full);
	Save(TEXT("menu_piped_720"), Menu(Cooling), FIntPoint(1280, 720));
	FMenuState Server = Cooling;
	Server.Product = static_cast<int32>(Product::AiExpansionServer);
	Server.Raw = FText::FromString(TEXT("자기장 발생기"));
	Server.SecondRaw = FText::FromString(TEXT("신경 양자 처리기"));
	Server.FluidKinds = 1;
	Server.PerLine = 4;
	Server.PerMinute = Server.MaxPerMinute = 8;
	Server.RawsPerMinute = 24;
	Server.FluidsPerMinute = 200;
	Server.Lines = Server.MaxLines = 2;
	Server.WidthTiles = 7;
	Server.DepthTiles = 7;
	Server.Belts = {2, 2, 2, 2, 2};
	Server.Blenders = 0;
	Server.Encoders = 2;
	Server.Megawatts = 4004;
	Server.Notes = {FText::FromString(TEXT("앞에서 볼 때 왼쪽부터 순서대로 번갈아 이어 주세요. 벨트: 자기장 발생기(분당 8개), 신경 양자 처리기(분당 8개), 중첩 발진기(분당 8개). 파이프: 들뜬 광자 물질(분당 200 m³).")), FText::FromString(TEXT("뒤쪽 파이프 2개로 암흑 물질 잔여물(분당 200 m³)도 나옵니다. 빼내지 않으면 기계가 멈춥니다."))};
	Save(TEXT("menu_encoded"), Menu(Server), Full);
	Save(TEXT("menu_encoded_720"), Menu(Server), FIntPoint(1280, 720));
	FMenuState Ingot = Server;
	Ingot.Product = static_cast<int32>(Product::FicsiteIngot);
	Ingot.Raw = FText::FromString(TEXT("재생 S.A.M."));
	Ingot.SecondRaw = FText::FromString(TEXT("철 주괴"));
	Ingot.RawKinds = 2;
	Ingot.FluidKinds = 0;
	Ingot.FluidsPerMinute = 0;
	Ingot.PerLine = 2.5;
	Ingot.PerMinute = Ingot.MaxPerMinute = 5;
	Ingot.OrePerMinute = 20;
	Ingot.SecondOrePerMinute = 120;
	Ingot.DepthTiles = 4;
	Ingot.Belts = {2, 2, 0, 1, 0};
	Ingot.Encoders = 0;
	Ingot.Converters = 2;
	Ingot.Megawatts = 802;
	Ingot.Notes = {FText::FromString(TEXT("앞에서 볼 때 왼쪽부터 재생 S.A.M., 철 주괴 순서로 번갈아 이어 주세요."))};
	Save(TEXT("menu_converted_720"), Menu(Ingot), FIntPoint(1280, 720));
	{
		FMenuState Early = Control;
		for (int32 Index = 12; Index < Early.Products.Num(); ++Index)
		{
			Early.Products[Index].bLocked = true;
		}
		Early.Blocked = FText::FromString(TEXT("먼저 해제해야 합니다: 제조기, 컨베이어 병합기 외 7가지"));
		const TCHAR* const Asked[][2] = {
			{TEXT("제조기"), TEXT("마일스톤 5단계: 산업용 제조업")},
			{TEXT("컨베이어 병합기"), TEXT("마일스톤 1단계: 물류")},
			{TEXT("컨베이어 벨트 Mk.1"), TEXT("허브 업그레이드 4")},
			{TEXT("전봇대 Mk.1"), TEXT("허브 업그레이드 2")},
			{TEXT("전선"), TEXT("허브 업그레이드 2")},
			{TEXT("컨베이어 승강기 Mk.1"), TEXT("마일스톤 1단계: 물류")},
			{TEXT("토대 (4 m)"), TEXT("마일스톤 1단계: 기지 건설")},
			{TEXT("적응형 제어 장치"), TEXT("마일스톤 5단계: 산업용 제조업")},
			{TEXT("대체: 자동 전선 배선 두 번째 레시피"), TEXT("하드 드라이브: 대체: 자동 전선 배선 두 번째 레시피")},
		};
		for (const auto& One : Asked)
		{
			Early.Unlocks.Add({FText::FromString(One[0]), FText::FromString(One[1])});
		}
		Save(TEXT("menu_manufactured_locked_720"), Menu(Early), FIntPoint(1280, 720));
		Save(TEXT("menu_four_raws_720"), Menu(Control), FIntPoint(1280, 720));
		FMenuState Mixed = Assembled;
		Mixed.SecondRaw = FText::FromString(TEXT("석탄"));
		Mixed.RawKinds = 2;
		Mixed.UnevenBelts = 9;
		Mixed.OrePerMinute = 266.4;
		Mixed.SecondOrePerMinute = 128.8;
		Mixed.Foundries = 6;
		Mixed.Notes = {FText::FromString(TEXT("앞에서 볼 때 왼쪽부터 철광석 3개(분당 180개), 철광석 3개(분당 86.4개), 석탄 3개(분당 128.8개)씩 번갈아 이어 주세요."))};
		Save(TEXT("menu_mixed_720"), Menu(Mixed), FIntPoint(1280, 720));
		FMenuState Parts = Mixed;
		Parts.LockedRecipes = 2;
		Parts.Recipes.Empty();
		Parts.Parts = {FText::FromString(TEXT("부품")), nullptr, 1, {Card(0, TEXT("밖에서 받기"), TEXT("한 줄에 분당 5개"), TEXT("강철 파이프 15개, 전선 40개")), Card(1, TEXT("이 공장에서 만들기"), TEXT("한 줄에 분당 3.8개"), TEXT("철광석 16.9개, 석탄 16.9개, 구리 광석 15개"))}};
		Save(TEXT("menu_parts_720"), Menu(Parts), FIntPoint(1280, 720));
		FMenuState Inside = Mixed;
		Inside.LockedRecipes = 0;
		Inside.Recipes.Empty();
		Inside.Inside = {FText::FromString(TEXT("재료")), nullptr, 0, {Card(0, TEXT("기본 배치"), TEXT("한 줄에 분당 2개"), TEXT("강화 철판 2개, 회전자 2개")), Card(1, TEXT("강화 철판, 회전자"), TEXT("기계 2대"), TEXT("분당 강화 철판 4개, 회전자 4개")),
			Card(2, TEXT("철판, 나사, 철봉"), TEXT("기계 4대"), TEXT("분당 철판 24개, 나사 148개, 철봉 20개")), Card(3, TEXT("철 주괴"), TEXT("기계 16대"), TEXT("분당 철 주괴 93개")), Card(4, TEXT("철광석"), TEXT("기계 21대"), TEXT("분당 철광석 93개"))}};
		Save(TEXT("menu_inside_usual"), Menu(Inside), Full);
		Save(TEXT("menu_inside_usual_720"), Menu(Inside), FIntPoint(1280, 720));
		Inside.Inside.Chosen = 4;
		Inside.PerLine = 2.0;
		Inside.PerMinute = 4.0;
		Inside.MaxPerMinute = 4.2;
		Inside.Lines = 2;
		Inside.MaxLines = 7;
		Inside.Storeys = 3;
		Inside.BuiltStoreys = 2;
		Inside.StoreyMeters = Inside.TopMeters = 16;
		Inside.SecondRaw = FText::GetEmpty();
		Inside.RawKinds = 1;
		Inside.Raw = FText::FromString(TEXT("철광석"));
		Inside.OrePerMinute = 93;
		Inside.UnevenBelts = 0;
		Inside.Belts.Ore = 5;
		Inside.Notes = {FText::FromString(TEXT("앞에서 볼 때 왼쪽부터 입구마다 분당 철광석 30, 12, 15, 24, 12개를 이어 주세요.")), FText::FromString(TEXT("층을 더 올려도 땅이 줄지 않아 2층으로 짓습니다."))};
		Save(TEXT("menu_inside"), Menu(Inside), Full);
		Save(TEXT("menu_inside_720"), Menu(Inside), FIntPoint(1280, 720));
		Inside.MaxLines = 36;
		Save(TEXT("menu_inside_many_720"), Menu(Inside), FIntPoint(1280, 720));
		Inside.Blocked = FText::FromString(TEXT("기계를 놓을 자리를 찾고 있습니다."));
		Inside.WidthTiles = Inside.DepthTiles = Inside.Lines = Inside.BuiltStoreys = 0;
		Inside.HeightMeters = 0;
		Inside.Notes.Empty();
		Inside.Materials.Empty();
		Save(TEXT("menu_inside_finding_720"), Menu(Inside), FIntPoint(1280, 720));
	}

	FMenuState Power = Assembled;
	Power.bPower = true;
	Power.Product = 20;
	Power.Supplies = {SupplyRow(TEXT("석탄"), {{1, 2, 1}, {1, 1, 1}, {1, 1, 1}})};
	Power.Raw = FText::FromString(TEXT("석탄"));
	Power.SecondRaw = FText::FromString(TEXT("물"));
	Power.PerLine = 75;
	Power.PerMinute = Power.MaxPerMinute = 300;
	Power.Lines = Power.Generators = 4;
	Power.MaxStoreys = 1;
	Power.OrePerMinute = 60;
	Power.SecondOrePerMinute = 180;
	Power.Extractors = 2;
	Power.Belts = {1, 0, 0, 1};
	Power.WidthTiles = 9;
	Power.DepthTiles = 5;
	Power.Notes = {FText::FromString(TEXT("물 추출기와 발전소까지의 파이프는 물가에 따로 놓아 주세요."))};
	Save(TEXT("menu_power"), Menu(Power), Full);
	Save(TEXT("menu_power_720"), Menu(Power), FIntPoint(1280, 720));

	FMenuState Store = Sample;
	Store.bStore = true;
	Store.bCanPlan = false;
	Store.Product = static_cast<int32>(FactoryArchitect::Product::LargeStorage);
	Store.Raw = FText::GetEmpty();
	Store.Supplies.Empty();
	Store.PerLine = 1;
	Store.PerMinute = Store.MaxPerMinute = Store.Lines = 6;
	Store.Storeys = 2;
	Store.StoreyMeters = 12;
	Store.HeightMeters = 31;
	Store.RawKinds = 0;
	Store.OrePerMinute = 0;
	Store.Smelters = Store.Constructors = 0;
	Store.Belts = {6, 6};
	Store.Slots = 288;
	Store.BeltPerMinute = 780;
	Store.Megawatts = 3;
	Store.Notes = {FText::FromString(TEXT("줄끼리 이어지지 않아 줄마다 다른 물건을 넣을 수 있습니다."))};
	Save(TEXT("menu_store_720"), Menu(Store), FIntPoint(1280, 720));

	FMenuState Coke = Power;
	Coke.Supplies.Empty();
	Coke.Raw = FText::FromString(TEXT("석유 코크스"));
	Coke.OrePerMinute = 100;
	Coke.Belts.Ore = 2;
	Coke.LockedRecipes = 1;
	Coke.LockedFuels = FText::FromString(TEXT("해제하면 고를 수 있는 연료: 압축 석탄 (MAM: 압축 석탄)"));
	Coke.Recipes = {{FText::FromString(TEXT("석탄 발전기")), nullptr, 1, {Card(0, TEXT("석탄"), TEXT("한 대에 75 MW"), TEXT("석탄 15개, 물 45 m³")), Card(1, TEXT("석유 코크스"), TEXT("한 대에 75 MW"), TEXT("석유 코크스 25개, 물 45 m³"))}}};
	Coke.Notes.Add(FText::FromString(TEXT("석유 코크스 벨트 2개를 건물 앞의 입구마다 이어 주세요.")));
	Save(TEXT("menu_coke_power_720"), Menu(Coke), FIntPoint(1280, 720));

	FMenuState Fuel = Power;
	Fuel.bFuelPower = true;
	Fuel.Product = static_cast<int32>(FactoryArchitect::Product::FuelPower);
	Fuel.Supplies.Empty();
	Fuel.Raw = FText::FromString(TEXT("터보 연료"));
	Fuel.SecondRaw = FText::GetEmpty();
	Fuel.RawKinds = Fuel.FluidKinds = 1;
	Fuel.PerLine = 250;
	Fuel.PerMinute = Fuel.MaxPerMinute = 500;
	Fuel.Lines = Fuel.MaxLines = Fuel.Generators = 2;
	Fuel.OrePerMinute = 0;
	Fuel.SecondOrePerMinute = 0;
	Fuel.FluidsPerMinute = 15;
	Fuel.Extractors = 0;
	Fuel.Belts = {0, 0, 0, 1};
	Fuel.WidthTiles = 7;
	Fuel.Notes = {FText::FromString(TEXT("터보 연료 파이프를 건물 앞의 입구 하나에 이어 주세요. 물은 필요 없습니다."))};
	Save(TEXT("menu_fuel_power_720"), Menu(Fuel), FIntPoint(1280, 720));

	FMenuState Bio = Power;
	Bio.bBiomassPower = true;
	Bio.Product = static_cast<int32>(FactoryArchitect::Product::BiomassPower);
	Bio.Supplies.Empty();
	Bio.Raw = FText::FromString(TEXT("고체 바이오 연료"));
	Bio.SecondRaw = FText::GetEmpty();
	Bio.PerLine = 30;
	Bio.PerMinute = Bio.MaxPerMinute = 180;
	Bio.Lines = Bio.MaxLines = Bio.Generators = 6;
	Bio.OrePerMinute = 24;
	Bio.SecondOrePerMinute = 0;
	Bio.Extractors = 0;
	Bio.Belts = {1, 0, 0, 0};
	Bio.WidthTiles = 7;
	Bio.DepthTiles = 4;
	Bio.Recipes = {{FText::FromString(TEXT("바이오매스 연소기")), nullptr, 1, {Card(0, TEXT("바이오매스"), TEXT("한 대에 30 MW"), TEXT("바이오매스 10개")), Card(1, TEXT("고체 바이오 연료"), TEXT("한 대에 30 MW"), TEXT("고체 바이오 연료 4개"))}}};
	Bio.Notes = {FText::FromString(TEXT("쓰는 전력만큼만 연료를 태웁니다. 물은 필요 없습니다."))};
	Save(TEXT("menu_bio_power_720"), Menu(Bio), FIntPoint(1280, 720));

	Bio.bMakesFuel = true;
	Bio.Raw = FText::FromString(TEXT("이파리"));
	Bio.OrePerMinute = 120;
	Bio.Constructors = 2;
	Bio.Megawatts = 8;
	Bio.Belts = {2, 0, 0, 0};
	Bio.DepthTiles = 6;
	Bio.Parts = {FText::FromString(TEXT("연료")), nullptr, 1, {Card(0, TEXT("밖에서 받기"), TEXT("한 대에 30 MW"), TEXT("바이오매스 10개")), Card(1, TEXT("이 발전소에서 만들기"), TEXT("한 대에 30 MW"), TEXT("이파리 20개"))}};
	Bio.Recipes = {{FText::FromString(TEXT("바이오매스 연소기")), nullptr, 0, {Card(0, TEXT("바이오매스"), TEXT("한 대에 30 MW"), TEXT("이파리 20개")), Card(1, TEXT("고체 바이오 연료"), TEXT("한 대에 30 MW"), TEXT("이파리 16개"))}}, {FText::FromString(TEXT("바이오매스")), nullptr, 0, {Card(0, TEXT("바이오매스 (이파리)"), TEXT("한 대에 30 MW"), TEXT("이파리 20개")), Card(1, TEXT("바이오매스 (나무)"), TEXT("한 대에 30 MW"), TEXT("나무 2개"))}}};
	Bio.Notes.Add(FText::FromString(TEXT("처음 켤 때와 연료가 떨어졌을 때는 연소기마다 이파리 100개나 나무 15개를 직접 넣어 주세요. 그 전기로 제작기가 돌아 연료를 이어 만듭니다.")));
	Save(TEXT("menu_bio_made_720"), Menu(Bio), FIntPoint(1280, 720));

	FMenuState Nuclear = Power;
	Nuclear.bNuclearPower = true;
	Nuclear.Product = static_cast<int32>(FactoryArchitect::Product::NuclearPower);
	Nuclear.Supplies.Empty();
	Nuclear.Raw = FText::FromString(TEXT("플루토늄 연료봉"));
	Nuclear.PerLine = Nuclear.PerMinute = Nuclear.MaxPerMinute = 2500;
	Nuclear.Lines = Nuclear.MaxLines = Nuclear.Generators = 1;
	Nuclear.OrePerMinute = 0.1;
	Nuclear.SecondOrePerMinute = 240;
	Nuclear.WastePerMinute = 1;
	Nuclear.Belts = {1, 1, 0, 1};
	Nuclear.WidthTiles = 6;
	Nuclear.DepthTiles = 8;
	Nuclear.HeightMeters = Nuclear.TopMeters = 40;
	Nuclear.Notes.Add(FText::FromString(TEXT("건물 앞의 오른쪽 벨트로 플루토늄 폐기물(분당 1개)이 나옵니다. 빼내지 않으면 발전이 멈춥니다. 방사능 주의: 플루토늄 연료봉, 플루토늄 폐기물.")));
	Save(TEXT("menu_nuclear_power_720"), Menu(Nuclear), FIntPoint(1280, 720));

	FMenuState Steel = Assembled;
	Steel.Product = 13;
	Steel.Supplies = {SupplyRow(TEXT("철 광석"), {{5, 3, 2}, {3, 3, 3}, {2, 3, 3}}), SupplyRow(TEXT("석탄"), {{5, 3, 2}, {3, 3, 3}, {2, 3, 3}})};
	Steel.SecondRaw = FText::FromString(TEXT("석탄"));
	Steel.PerLine = 11.25;
	Steel.PerMinute = 135;
	Steel.Storeys = 3;
	Steel.StoreyMeters = 12;
	Steel.Lines = 12;
	Steel.MaxPerMinute = 135;
	Steel.OrePerMinute = Steel.SecondOrePerMinute = 540;
	Steel.Belts = {12, 3, 12};
	Steel.Smelters = 0;
	Steel.Assemblers = 0;
	Steel.Foundries = 12;
	Steel.Constructors = 12;
	Steel.Megawatts = 240;
	Steel.WidthTiles = 10;
	Steel.DepthTiles = 7;
	Steel.HeightMeters = 40;
	Steel.Notes = {FText::FromString(TEXT("앞에서 볼 때 왼쪽부터 철 광석 3개, 석탄 3개씩 번갈아 이어 주세요."))};
	Save(TEXT("menu_steel"), Menu(Steel), Full);
	Steel.Notes.Add(FText::FromString(TEXT("컨베이어 벨트 Mk.2(분당 120개) 이상으로 이어 주세요.")));
	Steel.Notes.Add(FText::FromString(TEXT("소머슬룹 1개가 모자라 증폭하지 않습니다. 최대 생산은 분당 80개입니다.")));
	Save(TEXT("menu_supply_most_720"), Menu(Steel), FIntPoint(1280, 720));
	Save(TEXT("menu_steel_720"), Menu(Steel), FIntPoint(1280, 720));

	for (std::size_t Shape = 8; Shape < 12; ++Shape)
	{
		FMenuState Landmark = Sample;
		Landmark.Shape = Shape;
		Landmark.Style = Shape % 4;
		Landmark.WidthTiles = 7;
		Landmark.HeightMeters = 76;
		Landmark.bSpires = true;
		Save(FString::Printf(TEXT("menu_landmark_%d"), static_cast<int32>(Shape)), Menu(Landmark), Full);
		Save(FString::Printf(TEXT("menu_landmark_%d_720"), static_cast<int32>(Shape)), Menu(Landmark), FIntPoint(1280, 720));
	}

	for (std::size_t Facade = 1; Facade < 5; ++Facade)
	{
		FMenuState Dressed = Sample;
		Dressed.Facade = Facade;
		Dressed.Entrance = Facade % 2;
		Dressed.bFacade = true;
		Dressed.Shape = Facade;
		Dressed.Style = Facade % 4;
		Save(FString::Printf(TEXT("menu_facade_%d"), static_cast<int32>(Facade)), Menu(Dressed), Full);
		Save(FString::Printf(TEXT("menu_facade_%d_720"), static_cast<int32>(Facade)), Menu(Dressed), FIntPoint(1280, 720));
	}

	FMenuState Stacked = Sample;
	Stacked.Shape = 3;
	Stacked.Storeys = 3;
	Stacked.StoreyMeters = 12;
	Stacked.Lines = 9;
	Stacked.PerMinute = 180;
	Stacked.MaxPerMinute = 180;
	Stacked.OrePerMinute = 270;
	Stacked.Belts = {6, 3};
	Stacked.Smelters = 9;
	Stacked.Constructors = 9;
	Stacked.Megawatts = 96;
	Stacked.WidthTiles = 5;
	Stacked.DepthTiles = 7;
	Stacked.HeightMeters = 43;
	Save(TEXT("menu_storeys"), Menu(Stacked), Full);
	Save(TEXT("menu_storeys_720"), Menu(Stacked), FIntPoint(1280, 720));

	FMenuState Wide = Assembled;
	Wide.Style = 3;
	Wide.Shape = 4;
	Wide.Storeys = 2;
	Wide.StoreyMeters = 16;
	Wide.Lines = 8;
	Wide.PerMinute = 80.0 / 3.0;
	Wide.MaxPerMinute = 80.0 / 3.0;
	Wide.OrePerMinute = 320;
	Wide.Belts = {8, 2};
	Wide.Smelters = 16;
	Wide.Constructors = 24;
	Wide.Assemblers = 8;
	Wide.Megawatts = 280;
	Wide.WidthTiles = 10;
	Wide.DepthTiles = 11;
	Wide.HeightMeters = 29;
	Save(TEXT("menu_storeys_wide"), Menu(Wide), Full);

	FMenuState Tall = Sample;
	Tall.Style = 3;
	Tall.Shape = 1;
	Tall.WidthTiles = 6;
	Tall.Lines = 5;
	Tall.PerMinute = 100;
	Tall.Notes = {FText::FromString(TEXT("해제하지 않아 빠지는 장식: 입구 지붕")), FText::FromString(TEXT("재료가 부족해 빠지는 장식: 천장 조명"))};
	Tall.bCanopy = false;
	Save(TEXT("menu_decor"), Menu(Tall), Full);
	Save(TEXT("menu_decor_720"), Menu(Tall), FIntPoint(1280, 720));

	FMenuState Shaped = Sample;
	Shaped.WidthTiles = 7;
	for (std::size_t Shape = 5; Shape < 8; ++Shape)
	{
		Shaped.Shape = Shape;
		Shaped.Style = Shape % 4;
		Save(*FString::Printf(TEXT("menu_shape_%d_720"), static_cast<int32>(Shape)), Menu(Shaped), FIntPoint(1280, 720));
	}

	FMenuState Free = Sample;
	Free.bFree = true;
	Free.bWithBuilding = false;
	Free.HeightMeters = 0;
	Free.bPiers = false;
	Free.bCanopy = false;
	Free.bSign = false;
	Free.Style = 2;
	Save(TEXT("menu_free"), Menu(Free), Full);

	FMenuState Deck = Stacked;
	Deck.bWithBuilding = false;
	Deck.bDeck = true;
	Deck.bPiers = Deck.bCanopy = Deck.bSign = Deck.bFacade = false;
	Deck.HeightMeters = (Deck.Storeys - 1) * Deck.StoreyMeters + 9.0;
	Save(TEXT("menu_deck"), Menu(Deck), Full);
	Save(TEXT("menu_deck_720"), Menu(Deck), FIntPoint(1280, 720));
	Deck.bDeck = false;
	Save(TEXT("menu_bare"), Menu(Deck), Full);
	Save(TEXT("menu_bare_720"), Menu(Deck), FIntPoint(1280, 720));

	const auto Hud = [&](const FHudState& State, const std::vector<Notice>& Notices, double Now) {
		const TSharedRef<SArchitectHud> Widget = SNew(SArchitectHud, Theme);
		Widget->Show(State);
		Widget->ShowNotices(Notices, Now);
		return Widget;
	};
	FHudState Placing;
	Placing.bPlacing = true;
	Placing.Title = FText::FromString(TEXT("철판 분당 60개"));
	Placing.Placing = EPlacing::Ready;
	Placing.Snap = FText::FromString(TEXT("기존 토대에 맞춤"));
	Placing.Advice = FText::FromString(TEXT("입구 앞이 3.2m 낮습니다. 계단이나 경사로가 필요합니다.\n자리가 막혀 빠지는 장식: 앞뒤 기둥, 품목 간판"));
	Save(TEXT("hud_ready"), Hud(Placing, {}, 0), Full);
	FHudState Raised = Placing;
	Raised.bLocked = true;
	Raised.Snap = FText::FromString(TEXT("자리 고정됨 · 4 m 올림"));
	Save(TEXT("hud_raised_720"), Hud(Raised, {}, 0), FIntPoint(1280, 720));
	Placing.Placing = EPlacing::Short;
	Placing.Advice = FText::GetEmpty();
	Placing.bLocked = true;
	Placing.Snap = FText::FromString(TEXT("자리 고정됨 · 12 m 올림"));
	Placing.Reason = FText::FromString(TEXT("콘크리트 1,204개, 케이블 36개, 강화 철판 12개, 전선 340개, 철 막대 25개, 구리판 18개"));
	const std::vector<Notice> Three = {
		{1, NoticeKind::Success, L"공장을 지었습니다", L"철 광석 벨트 6개(합계 분당 270개)와 전력(96 MW)을 연결해 주세요. 제품은 벨트 3개로 나옵니다.", 0.0},
		{2, NoticeKind::Warning, L"싱글플레이에서만 쓸 수 있습니다", L"", 1.0},
		{3, NoticeKind::Error, L"되돌리지 못한 건물이 3개 있습니다", L"해체 도구로 직접 치워 주세요.", 2.0}};
	Save(TEXT("hud_short"), Hud(Placing, Three, 4.0), Full);
	const std::vector<Notice> FourRaws = {{1, NoticeKind::Success, L"공장을 지었습니다", L"재료 넷의 벨트 3개씩과 전력(189 MW)을 연결해 주세요. 앞에서 볼 때 왼쪽부터 자동 배선기 3개(분당 15개), 회로 기판 3개(분당 15개), 고중량 모듈식 골조 3개(분당 3개), 컴퓨터 3개(분당 6개)씩 번갈아 이어 주세요. 제품은 벨트 3개로 나옵니다.", 0.0}};
	Save(TEXT("hud_four_raws_720"), Hud(FHudState(), FourRaws, 1.0), FIntPoint(1280, 720));
	Placing.Placing = EPlacing::Blocked;
	Placing.bLocked = false;
	Placing.Snap = FText::GetEmpty();
	Placing.Reason = FText::FromString(TEXT("다른 건물과 겹칩니다: 토대(1m) (바닥 아래). 토대는 칸, 방향, 높이가 공장과 맞아야 합니다."));
	Save(TEXT("hud_blocked"), Hud(Placing, {}, 0), Full);
	Save(TEXT("hud_blocked_720"), Hud(Placing, Three, 4.0), FIntPoint(1280, 720));
	Save(TEXT("hud_blocked_2160"), Hud(Placing, Three, 4.0), FIntPoint(3840, 2160));

	FHudState RoadStart;
	RoadStart.bPlacing = true;
	RoadStart.bRoad = true;
	RoadStart.Placing = EPlacing::Ready;
	RoadStart.Title = FText::FromString(TEXT("도로 폭 16 m"));
	RoadStart.Snap = FText::FromString(TEXT("기존 토대에 이음"));
	Save(TEXT("hud_road_start"), Hud(RoadStart, {}, 0), Full);
	FHudState RoadEnd = RoadStart;
	RoadEnd.bHasStart = true;
	RoadEnd.Title = FText::FromString(TEXT("도로 폭 16 m · 트러스 다리 · 길이 184 m"));
	RoadEnd.Advice = FText::FromString(TEXT("시작 부분이 땅보다 3 m 높습니다. 끝 부분이 땅보다 12 m 높습니다. 곧은 구간이 24 m 보다 짧아 트러스 다리 없이 짓습니다."));
	Save(TEXT("hud_road_end_720"), Hud(RoadEnd, {}, 0), FIntPoint(1280, 720));
	RoadEnd.Placing = EPlacing::Blocked;
	RoadEnd.Advice = FText::GetEmpty();
	RoadEnd.Reason = FText::FromString(TEXT("시작한 토대에서 바로 오르기에는 땅이 가파릅니다. 시작점을 옮기거나 가파른 경사를 골라 주세요."));
	Save(TEXT("hud_road_blocked_720"), Hud(RoadEnd, Three, 4.0), FIntPoint(1280, 720));
	FHudState RailEnd = RoadStart;
	RailEnd.bRail = true;
	RailEnd.bHasStart = true;
	RailEnd.Title = FText::FromString(TEXT("복선 철도 · 길이 184 m"));
	RailEnd.Snap = FText::FromString(TEXT("기존 선로에 이음"));
	Save(TEXT("hud_rail_end_720"), Hud(RailEnd, {}, 0), FIntPoint(1280, 720));
	FHudState Loop = RoadStart;
	Loop.bRail = Loop.bDock = Loop.bLoop = true;
	Loop.Title = FText::FromString(TEXT("되돌림 고리"));
	Loop.Snap = FText::FromString(TEXT("기존 선로에 이음"));
	Loop.Advice = FText::FromString(TEXT("기차가 고리를 돌아 옆 선로로 돌아옵니다."));
	Save(TEXT("hud_rail_loop_720"), Hud(Loop, {}, 0), FIntPoint(1280, 720));
	FHudState Station = RoadStart;
	Station.bDock = true;
	Station.Title = FText::FromString(TEXT("기차역 · 화물 2칸"));
	Station.Snap = FText::FromString(TEXT("기존 선로에 이음"));
	Station.Advice = FText::FromString(TEXT("벨트는 화살표, 전력은 노란 표시에 이어 주세요."));
	Save(TEXT("hud_dock_720"), Hud(Station, {}, 0), FIntPoint(1280, 720));
	Station.bFluid = true;
	Station.Title = FText::FromString(TEXT("기차역 · 유체 2칸"));
	Station.Advice = FText::FromString(TEXT("파이프는 화살표, 전력은 노란 표시에 이어 주세요."));
	Save(TEXT("hud_dock_fluid_720"), Hud(Station, {}, 0), FIntPoint(1280, 720));
	Station.bFluid = false;
	Station.Title = FText::FromString(TEXT("기차역 · 화물 2칸"));
	Station.Placing = EPlacing::Blocked;
	Station.Snap = Station.Advice = FText::GetEmpty();
	Station.Reason = FText::FromString(TEXT("복선의 끝에는 놓을 수 없습니다. 플랫폼이 옆 선로를 덮습니다. 단선으로 떼어 낸 뒤 지어 주세요."));
	Save(TEXT("hud_dock_blocked_720"), Hud(Station, {}, 0), FIntPoint(1280, 720));
	Station.bYard = true;
	Station.Title = FText::FromString(TEXT("트럭 정류장 3곳"));
	Station.Reason = FText::FromString(TEXT("도로의 가로등이나 구조물이 드나드는 자리를 막거나, 다른 정류장의 뒤쪽입니다. 반대쪽이나 다른 도로를 골라 주세요."));
	Save(TEXT("hud_yard_blocked_720"), Hud(Station, {}, 0), FIntPoint(1280, 720));
	Station.Placing = EPlacing::Ready;
	Station.Reason = FText::GetEmpty();
	Station.Snap = FText::FromString(TEXT("기존 도로의 옆에 붙임"));
	Station.Advice = FText::FromString(TEXT("벨트는 흰 화살표, 연료 벨트는 주황 화살표, 전력은 노란 표시에 이어 주세요. 기존 도로의 난간 8개를 치웁니다."));
	Save(TEXT("hud_yard_720"), Hud(Station, {}, 0), FIntPoint(1280, 720));
	FHudState Mined;
	Mined.bPlacing = Mined.bRoad = Mined.bMine = true;
	Mined.Title = FText::FromString(TEXT("연결"));
	Save(TEXT("hud_mine_search_720"), Hud(Mined, {}, 0), FIntPoint(1280, 720));
	Mined.bHasStart = true;
	Mined.Placing = EPlacing::Ready;
	Mined.Title = FText::FromString(TEXT("철광석 · 순도 높음 · 채굴기 Mk.2 · 컨베이어 벨트 Mk.3"));
	Mined.Snap = FText::FromString(TEXT("분당 240개"));
	Mined.Advice = FText::FromString(TEXT("채굴기에 전력 15 MW 를 이어 주세요. 입구에는 분당 270개가 들어 30개가 모자랍니다."));
	Save(TEXT("hud_mine_720"), Hud(Mined, {}, 0), FIntPoint(1280, 720));
	Mined.Snap = FText::FromString(TEXT("분당 240개 · 입구 8곳"));
	Mined.Advice = FText::FromString(TEXT("채굴기에 전력 15 MW 를 이어 주세요. 입구에는 분당 240개가 들어 광맥에 30개가 남습니다."));
	Save(TEXT("hud_mine_shared_720"), Hud(Mined, {}, 0), FIntPoint(1280, 720));
	Mined.Placing = EPlacing::Blocked;
	Mined.Snap = Mined.Advice = FText::GetEmpty();
	Mined.Reason = FText::FromString(TEXT("이 입구의 기계에는 같은 재료(철광석)가 다른 벨트로 이미 들어옵니다. 다른 입구를 골라 주세요."));
	Save(TEXT("hud_mine_blocked_720"), Hud(Mined, {}, 0), FIntPoint(1280, 720));
	Mined.Placing = EPlacing::Ready;
	Mined.bOutlet = true;
	Mined.Reason = FText::GetEmpty();
	Mined.Title = FText::FromString(TEXT("강화 철판 · 컨베이어 벨트 Mk.1"));
	Mined.Snap = FText::FromString(TEXT("분당 60개"));
	Mined.Advice = FText::FromString(TEXT("출구에서는 분당 75개가 나오지만 해제한 벨트로는 60개까지 나릅니다. 입구에는 분당 20개가 들어 40개가 남습니다."));
	Save(TEXT("hud_outlet_720"), Hud(Mined, {}, 0), FIntPoint(1280, 720));
	FHudState Wired;
	Wired.bPlacing = Wired.bRoad = Wired.bMine = Wired.bWire = Wired.bHasStart = true;
	Wired.Placing = EPlacing::Ready;
	Wired.Title = FText::FromString(TEXT("전신주 Mk.1 → 전신주 Mk.1"));
	Wired.Snap = FText::FromString(TEXT("발전 150 MW · 최대 소비 212.5 MW"));
	Wired.Advice = FText::FromString(TEXT("전봇대 2개를 세웁니다. 모든 기계가 돌면 전력이 62.5 MW 모자라 차단기가 내려갑니다. 차단기가 내려간 전력망입니다. 이은 뒤 차단기를 올려 주세요."));
	Save(TEXT("hud_wire_720"), Hud(Wired, {}, 0), FIntPoint(1280, 720));
	FlushRenderingCommands();
	if (Drawn == 0)
	{
		UE_LOG(LogArchitectPreview, Error, TEXT("PREVIEW no screen is named %s"), *Only);
		return 1;
	}
	return Failures;
}
