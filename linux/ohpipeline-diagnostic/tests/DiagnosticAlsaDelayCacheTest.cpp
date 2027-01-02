#include "DiagnosticAlsaDelayCache.h"

#include <cassert>
#include <iostream>

namespace {

void TestNoHistory()
{
    DiagnosticAlsaDelayCache cache;
    unsigned int cached = 99;
    assert(cache.Report(false, true, 0, cached) == 0);
    assert(cached == 0);
}

void TestRunningDelayIsUsedInPrepared()
{
    DiagnosticAlsaDelayCache cache;
    unsigned int cached = 0;
    assert(cache.Report(true, false, 1086720, cached) == 1086720);
    assert(cached == 1086720);
    assert(cache.Report(false, true, 0, cached) == 1086720);
    assert(cached == 1086720);
}

void TestOnlyNonZeroRunningDelayIsCached()
{
    DiagnosticAlsaDelayCache cache;
    unsigned int cached = 0;
    cache.Report(true, false, 1075200, cached);
    assert(cache.Report(true, false, 0, cached) == 0);
    assert(cached == 1075200);
    assert(cache.Report(false, true, 0, cached) == 1075200);
    assert(cached == 1075200);
}

void TestOtherStatesAndActualPreparedDelayPassThrough()
{
    DiagnosticAlsaDelayCache cache;
    unsigned int cached = 0;
    cache.Report(true, false, 1075200, cached);
    assert(cache.Report(false, false, 0, cached) == 0);
    assert(cache.Report(false, false, 640, cached) == 640);
    assert(cache.Report(false, true, 1176, cached) == 1176);
    assert(cached == 1075200);
    assert(cache.Report(false, true, 0, cached) == 1075200);
    assert(cached == 1075200);
}

void TestNewRunningDelayReplacesHistory()
{
    DiagnosticAlsaDelayCache cache;
    unsigned int cached = 0;
    cache.Report(true, false, 1075200, cached);
    assert(cache.Report(true, false, 1208320, cached) == 1208320);
    assert(cached == 1208320);
    assert(cache.Report(false, true, 0, cached) == 1208320);
    assert(cached == 1208320);
}

void TestCachesAreIndependent()
{
    DiagnosticAlsaDelayCache first;
    DiagnosticAlsaDelayCache second;
    unsigned int firstCached = 0;
    unsigned int secondCached = 0;
    first.Report(true, false, 1075200, firstCached);
    assert(second.Report(false, true, 0, secondCached) == 0);
    assert(secondCached == 0);
    assert(first.Report(false, true, 0, firstCached) == 1075200);
    assert(firstCached == 1075200);
}

}

int main()
{
    TestNoHistory();
    TestRunningDelayIsUsedInPrepared();
    TestOnlyNonZeroRunningDelayIsCached();
    TestOtherStatesAndActualPreparedDelayPassThrough();
    TestNewRunningDelayReplacesHistory();
    TestCachesAreIndependent();
    std::cout << "DiagnosticAlsaDelayCache: all tests passed\n";
    return 0;
}
