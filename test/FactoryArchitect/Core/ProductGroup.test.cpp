#include "ProductGroup.h"
#include "TestRunner.h"

#include <algorithm>
#include <set>
#include <string>

using namespace FactoryArchitect;

TEST_CASE("TC#322 품목마다 카테고리가 하나이고 카테고리마다 두 줄을 넘지 않는다")
{
	std::set<std::wstring> names;
	for (const ProductGroup& group : ProductGroups())
	{
		const std::wstring name = group.Name;
		CHECK(!name.empty() && name.find(L' ') == std::wstring::npos);
		CHECK(names.insert(name).second);
		CHECK(!group.Products.empty() && group.Products.size() <= MaxGroupProducts);
	}
	for (std::size_t index = 0; index < ProductCount; ++index)
	{
		const Product item = static_cast<Product>(index);
		std::size_t seen = 0;
		for (std::size_t group = 0; group < ProductGroups().size(); ++group)
		{
			const auto& products = ProductGroups()[group].Products;
			const std::size_t here = static_cast<std::size_t>(std::count(products.begin(), products.end(), item));
			CHECK(here == 0 || GroupOf(item) == group);
			seen += here;
		}
		CHECK(seen == 1);
	}
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
