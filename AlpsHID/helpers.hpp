//
//  helpers.hpp
//  VoodooI2C
//
//  Created by Alexandre on 31/07/2017.
//  Copyright © 2017 Alexandre Daoud. All rights reserved.
//

#ifndef helpers_hpp
#define helpers_hpp

#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <os/log.h>
#include <pexpert/pexpert.h>

extern bool alpsDebugEnabled;
extern bool alpsVerboseEnabled;
extern os_log_t alpsLogHandle;

#define SYSLOG(str, ...) os_log(alpsLogHandle ? alpsLogHandle : OS_LOG_DEFAULT, "AlpsHID: " str "\n", ##__VA_ARGS__)

#if DEBUG
#define DBGLOG(str, ...) do { if (alpsDebugEnabled) os_log_info(alpsLogHandle ? alpsLogHandle : OS_LOG_DEFAULT, "AlpsHID: [DBG] " str "\n", ##__VA_ARGS__); } while (0)
#define VLOG(str, ...) do { if (alpsDebugEnabled && alpsVerboseEnabled) os_log_info(alpsLogHandle ? alpsLogHandle : OS_LOG_DEFAULT, "AlpsHID: [VRB] " str "\n", ##__VA_ARGS__); } while (0)
#else
#define DBGLOG(str, ...) do { } while (0)
#define VLOG(str, ...) do { } while (0)
#endif

#ifndef EXPORT
#define EXPORT __attribute__((visibility("default")))
#endif

#define kIOPMPowerOff                       0
#define kVoodooI2CIOPMNumberPowerStates     2

#define BIT(nr) (1UL << (nr))

UInt16 abs(SInt16 x);

const char* getMatchedName(IOService* provider);

inline void setOSDictionaryNumber(OSDictionary* dictionary, const char * key, UInt32 number) {
    if (OSNumber* os_number = OSNumber::withNumber(number, 32)) {
        dictionary->setObject(key, os_number);
        os_number->release();
    }
}

enum VoodooI2CState {
    kVoodooI2CStateOff = 0,
    kVoodooI2CStateOn = 1
};

static IOPMPowerState VoodooI2CIOPMPowerStates[kVoodooI2CIOPMNumberPowerStates] = {
    {1, kIOPMPowerOff, kIOPMPowerOff, kIOPMPowerOff, 0, 0, 0, 0, 0, 0, 0, 0},
    {1, kIOPMPowerOn, kIOPMPowerOn, kIOPMPowerOn, 0, 0, 0, 0, 0, 0, 0, 0}
};

#endif /* helpers_hpp */
