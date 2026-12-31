//
//  helpers.cpp
//  VoodooI2C
//
//  Created by Alexandre on 31/07/2017.
//  Copyright © 2017 Alexandre Daoud. All rights reserved.
//

#include "helpers.hpp"

const char* getMatchedName(IOService* provider) {
    if (!provider)
        return "(null)";
    OSData *data = OSDynamicCast(OSData, provider->getProperty("name"));
    if (!data || data->getLength() == 0)
        return "(null)";
    const char* bytes = (const char*)(data->getBytesNoCopy());
    return (bytes && bytes[data->getLength() - 1] == '\0') ? bytes : "(null)";
}

UInt16 abs(SInt16 x) {
    if (x < 0)
        return x * -1;
    return x;
}
