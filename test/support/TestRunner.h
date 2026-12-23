#pragma once

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace TestRunner
{
struct Case
{
	const char* Name;
	void (*Run)();
};

inline std::vector<Case>& Cases()
{
	static std::vector<Case> cases;
	return cases;
}

inline int& Failures()
{
	static int failures = 0;
	return failures;
}

struct Registration
{
	Registration(const char* name, void (*run)()) { Cases().push_back({name, run}); }
};

inline void Check(bool passed, const char* expression, const char* file, int line)
{
	if (!passed)
	{
		++Failures();
		std::printf("  %s:%d: %s\n", file, line, expression);
	}
}

inline bool Near(double actual, double expected)
{
	return std::abs(actual - expected) < 1e-9;
}

inline int Main(int argc, char** argv)
{
	int ran = 0;
	for (const Case& test : Cases())
	{
		if (argc > 1)
		{
			const std::size_t length = std::strlen(argv[1]);
			if (std::strncmp(test.Name, argv[1], length) != 0 || test.Name[length] != ' ')
			{
				continue;
			}
		}
		++ran;
		const int before = Failures();
		test.Run();
		std::printf("[%s] %s\n", Failures() == before ? "PASS" : "FAIL", test.Name);
	}
	return ran > 0 && Failures() == 0 ? 0 : 1;
}
}

#define TEST_JOIN_INNER(a, b) a##b
#define TEST_JOIN(a, b) TEST_JOIN_INNER(a, b)
#define TEST_CASE(name)                                                                              \
	static void TEST_JOIN(TestBody, __LINE__)();                                                     \
	static const TestRunner::Registration TEST_JOIN(testRegistration, __LINE__){                     \
		name, &TEST_JOIN(TestBody, __LINE__)};                                                       \
	static void TEST_JOIN(TestBody, __LINE__)()
#define CHECK(expression) TestRunner::Check(static_cast<bool>(expression), #expression, __FILE__, __LINE__)
