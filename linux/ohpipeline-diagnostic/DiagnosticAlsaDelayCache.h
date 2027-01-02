#ifndef HEADER_DIAGNOSTIC_ALSA_DELAY_CACHE
#define HEADER_DIAGNOSTIC_ALSA_DELAY_CACHE

#include <atomic>

class DiagnosticAlsaDelayCache
{
public:
    DiagnosticAlsaDelayCache()
        : iLastRunningDelayJiffies(0)
    {
    }

    unsigned int Report(bool aRunning, bool aPrepared, unsigned int aActualDelayJiffies,
                        unsigned int& aCachedDelayJiffies)
    {
        if (aRunning && aActualDelayJiffies != 0) {
            iLastRunningDelayJiffies.store(aActualDelayJiffies);
        }
        aCachedDelayJiffies = iLastRunningDelayJiffies.load();
        if (aPrepared && aActualDelayJiffies == 0) {
            return aCachedDelayJiffies;
        }
        return aActualDelayJiffies;
    }

private:
    std::atomic<unsigned int> iLastRunningDelayJiffies;
};

#endif
