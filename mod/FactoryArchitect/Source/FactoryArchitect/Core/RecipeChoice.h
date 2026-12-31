#pragma once

#include "FactoryPlan.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace FactoryArchitect
{
struct RecipeFacts
{
	RecipeKind Kind;
	Part Machine;
	// 이 레시피로 시작하는 기계 한 대가 바깥 벨트에서 받는 재료의 수.
	int OutsideInputs;
	// 같은 품목을 만드는 기본 레시피. 기본 레시피는 자신이다.
	RecipeKind Base;
	// 재료를 만드는 앞 단계의 기본 레시피. 재료를 밖에서 받거나 레인을 모으는 레시피는 비어 있다.
	std::optional<RecipeKind> Before;
	// 재료 가운데 뒤의 이만큼은 파이프로 받는다.
	int Fluids = 0;
	// 제품과 함께 다른 것 하나가 나온다. 제품이 고체면 유체이고, 유체면 고체다.
	bool GivesByproduct = false;
	bool MakesFluid = false;
};

const RecipeFacts& FactsOf(RecipeKind recipe);
// 파이프로 나오고 m³ 로 센다.
bool MakesFluid(Product product);

bool Generates(Part machine);
bool IsAlternate(RecipeKind recipe);

// 조립기 한 대의 두 부품을 만드는 기본 레시피. 앞 레인의 것과 옆 레인의 것이다.
struct PartMakers
{
	RecipeKind Front;
	RecipeKind Side;
};

// 표의 레시피로 만들 수 없는 부품이 드는 레시피는 비어 있다.
std::optional<PartMakers> PartsOf(RecipeKind recipe);

struct Production
{
	// 레인마다 원료를 받는 단계부터의 레시피.
	std::vector<std::vector<RecipeKind>> Lanes;
	// 첫째는 레인 둘을 모으고, 그다음은 앞 조립의 제품과 다음 레인을 모은다.
	std::vector<RecipeKind> Assemblies;
	// 발전기가 태울 것을 만드는 단계. 원료를 받는 단계부터다.
	std::vector<RecipeKind> Fuel;
};

// 고른 대체 레시피 가운데 이 품목의 단계가 아닌 것은 쓰지 않는다.
Production ProductionOf(const Request& request);
// 두 부품이나 연료를 밖에서 받을지 안에서 만들지 고를 수 있다.
bool CanChooseParts(const Request& request);
std::vector<RecipeKind> RecipesIn(const Production& production);
// 모든 레인이 같은 원료 하나로 시작하면 입구 하나를 나눠 쓴다.
bool SharesInlets(const Production& production);

// 발전소의 물도 유체다.
bool IsFluid(const RawFlow& raw);

struct RawInlet
{
	RecipeKind Recipe;
	std::size_t Input;
};

// 순서는 Plan 의 Raws 와 같다. 계획하지 못해도 알 수 있다.
std::vector<RawInlet> InletsOf(const Production& production);
// 조립마다 앞에서 오는 재료와 옆 레인에서 오는 재료를 만드는 레시피.
std::array<RecipeKind, 2> IngredientsOf(const Production& production, std::size_t assembly);
// 고른 품목을 마지막에 만드는 레시피.
RecipeKind RecipeOf(const Request& request);

// 같은 품목을 만드는 다른 선택을 대신한다. 기본 레시피를 주면 선택을 지운다.
Request WithRecipe(Request request, RecipeKind recipe);
void DropLockedRecipes(Request& request, const Catalog& catalog);

struct RecipeStep
{
	RecipeKind Chosen;
	// 기본 레시피가 맨 앞이다.
	std::vector<RecipeKind> Choices;
	// 배치할 수 있지만 해제하지 않은 대체 레시피의 수.
	std::size_t Locked = 0;
};

// 원료 쪽 단계부터.
std::vector<RecipeStep> RecipeStepsOf(const Request& request, const Catalog& catalog);
}
