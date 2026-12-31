/* This code is derived and adapted from VoodooI2CHID's Multitouch Event Driver and Precision
 * Touchpad Event Driver (https://github.com) and the Linux kernel driver
 * for the ALPS T4/U1 touchpad (https://github.com)
 */

#include "AlpsHID.hpp"

#define super IOHIDEventService
OSDefineMetaClassAndStructors(AlpsHIDEventDriver, IOHIDEventService);

bool alpsDebugEnabled = false;
bool alpsVerboseEnabled = false;
os_log_t alpsLogHandle = nullptr;

void AlpsHIDEventDriver::sendToVoodooInput(UInt32 type, void *data, UInt32 size) {
    IOService* target = nullptr;
    if (client_lock)
        IOLockLock(client_lock);
    if (voodooInputInstance) {
        target = voodooInputInstance;
        target->retain();
    }
    if (client_lock)
        IOLockUnlock(client_lock);
    if (target) {
        super::messageClient(type, target, data, size);
        target->release();
    }
}

bool AlpsHIDEventDriver::t4_device_init() {
    ready = false;

    if (!hid_interface) {
        SYSLOG("T4 init failed: hid_interface is null");
        return false;
    }

    UInt8 tmp = 0, sen_line_num_x = 0, sen_line_num_y = 0;
    alps_dev pri_data = {};
    IOReturn ret = kIOReturnSuccess;

    if (hid_interface->getProductID() == HID_PRODUCT_ID_T4_BTNLESS) {
        ret = t4_read_write_register(T4_PRM_ID_CONFIG_3, &tmp, 0, true);
        if (ret != kIOReturnSuccess) {
            SYSLOG("failed T4_PRM_ID_CONFIG_3 (0x%x)", ret);
            return false;
        }
        sen_line_num_x = 16 + ((tmp & 0x0F) | (tmp & 0x08 ? 0xF0 : 0));
        sen_line_num_y = 12 + (((tmp & 0xF0) >> 4) | (tmp & 0x80 ? 0xF0 : 0));

        ret = t4_read_write_register(PRM_SYS_CONFIG_1, &tmp, 0, true);
        if (ret != kIOReturnSuccess) {
            SYSLOG("failed PRM_SYS_CONFIG_1 read (0x%x)", ret);
            return false;
        }
    } else {
        sen_line_num_x = 20;
        sen_line_num_y = 12;

        // Best effort: preserve the other config bits; on failure keep the previous behavior (tmp = 0).
        if (t4_read_write_register(PRM_SYS_CONFIG_1, &tmp, 0, true) != kIOReturnSuccess) {
            tmp = 0;
        }
    }

    pri_data.x_max = sen_line_num_x * T4_COUNT_PER_ELECTRODE;
    pri_data.x_min = T4_COUNT_PER_ELECTRODE;
    pri_data.y_max = sen_line_num_y * T4_COUNT_PER_ELECTRODE;
    pri_data.y_min = T4_COUNT_PER_ELECTRODE;
    pri_data.x_active_len_mm = 102;
    pri_data.y_active_len_mm = 61;
    pri_data.btn_cnt = 1;

    tmp |= 0x02;

    ret = t4_read_write_register(PRM_SYS_CONFIG_1, nullptr, tmp, false);
    if (ret != kIOReturnSuccess) {
        SYSLOG("failed PRM_SYS_CONFIG_1 write (0x%x)", ret);
        return false;
    }

    ret = t4_read_write_register(T4_PRM_FEED_CONFIG_1, nullptr, T4_I2C_ABS, false);
    if (ret != kIOReturnSuccess) {
        SYSLOG("failed T4_PRM_FEED_CONFIG_1 (0x%x)", ret);
        return false;
    }

    ret = t4_read_write_register(T4_PRM_FEED_CONFIG_4, nullptr, T4_FEEDCFG4_ADVANCED_ABS_ENABLE, false);
    if (ret != kIOReturnSuccess) {
        SYSLOG("failed T4_PRM_FEED_CONFIG_4 (0x%x)", ret);
        return false;
    }

    pri_data.max_fingers = 5;
    has_sp = false;

    UInt32 physX = pri_data.x_active_len_mm * 100;
    UInt32 physY = pri_data.y_active_len_mm * 100;

    SYSLOG("T4 init (%s, PID 0x%04x, %s): sens(%u x %u) -> logical(%u x %u) physical(%u x %u [0.01mm])",
           name ? name : "ALPS", hid_interface->getProductID(), is_usb ? "USB" : "I2C",
           sen_line_num_x, sen_line_num_y, pri_data.x_max, pri_data.y_max, physX, physY);

    setProperty(VOODOO_INPUT_LOGICAL_MAX_X_KEY, pri_data.x_max, 32);
    setProperty(VOODOO_INPUT_LOGICAL_MAX_Y_KEY, pri_data.y_max, 32);
    setProperty(VOODOO_INPUT_PHYSICAL_MAX_X_KEY, physX, 32);
    setProperty(VOODOO_INPUT_PHYSICAL_MAX_Y_KEY, physY, 32);

    if (hid_interface) {
        IOBufferMemoryDescriptor* drain = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        if (drain) {
            hid_interface->getReport(drain, kIOHIDReportTypeInput, T4_INPUT_REPORT_ID);
            drain->release();
        }
    }

    ready = true;
    return true;
}

void AlpsHIDEventDriver::handleInterruptReport(AbsoluteTime timestamp, IOMemoryDescriptor *report, IOHIDReportType report_type, UInt32 report_id) {
    if (!is_usb && post_wake_i2c && report_type == kIOHIDReportTypeInput && ready && !ignore_all) {
        uint64_t now_abs = 0, now_ns = 0;
        clock_get_uptime(&now_abs);
        absolutetime_to_nanoseconds(now_abs, &now_ns);
        uint64_t delta_ns = (last_hw_irq_ns > 0 && now_ns > last_hw_irq_ns) ? (now_ns - last_hw_irq_ns) : 0;
        last_hw_irq_ns = now_ns;
        last_touch_ns = now_ns;
        if ((delta_ns == 0 || delta_ns > 35000000ULL) && poll_timer && poll_report && !poll_active) {
            poll_active = true;
            stat_poll_starts++;
            if (delta_ns > 35000000ULL) {
                DBGLOG("%s (%s): Post-wake I2C touch resumed after %llu ms gap, enabling 100Hz adaptive fallback poll",
                       getName(), name ? name : "unknown", delta_ns / 1000000ULL);
            }
            poll_timer->setTimeoutMS(10);
        }
    }
    switch (dev_type) {
        case T4:
            t4_raw_event(timestamp, report, report_type, report_id);
            break;
        case U1:
            u1_raw_event(timestamp, report, report_type, report_id);
            break;
    }
}

void AlpsHIDEventDriver::closeHIDInterface() {
    if (hid_interface) {
        hid_interface->close(this);
        hid_interface = nullptr;
    }
}

bool AlpsHIDEventDriver::start(IOService* provider) {
    if (!super::start(provider))
        return false;

    work_loop = getWorkLoop();
    if (!work_loop) {
        closeHIDInterface();
        return false;
    }

    work_loop->retain();

    command_gate = IOCommandGate::commandGate(this);
    if (!command_gate) {
        OSSafeReleaseNULL(work_loop);
        closeHIDInterface();
        return false;
    }

    if (work_loop->addEventSource(command_gate) != kIOReturnSuccess) {
        OSSafeReleaseNULL(command_gate);
        OSSafeReleaseNULL(work_loop);
        closeHIDInterface();
        return false;
    }

    wake_timer = IOTimerEventSource::timerEventSource(this, OSMemberFunctionCast(IOTimerEventSource::Action, this, &AlpsHIDEventDriver::onWakeTimer));
    if (wake_timer) {
        if (work_loop->addEventSource(wake_timer) != kIOReturnSuccess) {
            OSSafeReleaseNULL(wake_timer);
        }
    }

    poll_timer = IOTimerEventSource::timerEventSource(this, OSMemberFunctionCast(IOTimerEventSource::Action, this, &AlpsHIDEventDriver::onPollTimer));
    if (poll_timer) {
        if (work_loop->addEventSource(poll_timer) != kIOReturnSuccess) {
            OSSafeReleaseNULL(poll_timer);
        }
    }
    poll_report = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);

    max_after_typing = 500000000;
    key_time = 0;
    ignore_all = false;

    if (OSNumber* quietTimeAfterTyping = OSDynamicCast(OSNumber, getProperty("QuietTimeAfterTyping"))) {
        max_after_typing = quietTimeAfterTyping->unsigned64BitValue() * 1000000;
    }

    return true;
}

bool AlpsHIDEventDriver::handleStart(IOService* provider) {
    hid_interface = OSDynamicCast(IOHIDInterface, provider);
    if (!hid_interface)
        return false;

    UInt32 vendorID = hid_interface->getVendorID();
    if (vendorID != ALPS_VENDOR && vendorID != CIRQUE_VENDOR) {
        hid_interface = nullptr;
        return false;
    }

    switch (hid_interface->getProductID()) {
        case HID_PRODUCT_ID_T4_USB:
        case HID_PRODUCT_ID_T4_USB_2:
        case HID_PRODUCT_ID_T4_USB_3:
        case HID_PRODUCT_ID_T4_USB_4:
        case HID_PRODUCT_ID_G1:
        case HID_PRODUCT_ID_T4_BTNLESS:
            dev_type = T4;
            break;

        case HID_PRODUCT_ID_U1:
        case HID_PRODUCT_ID_U1_OLDMAN:
        case HID_PRODUCT_ID_U1_UNICORN_LEGACY:
        case HID_PRODUCT_ID_U1_DUAL:
        case HID_PRODUCT_ID_U1_DUAL_PTP:
        case HID_PRODUCT_ID_U1_PTP_1:
        case HID_PRODUCT_ID_U1_PTP_2:
        case HID_PRODUCT_ID_U1_DUAL_3BTN_PTP:
        case HID_PRODUCT_ID_U1_1222:
            dev_type = U1;
            break;

        default:
            hid_interface = nullptr;
            return false;
    }

    is_usb = false;
    OSString* transport = hid_interface->getTransport();
    if (transport && strncmp(transport->getCStringNoCopy(), kIOHIDTransportUSBValue, strlen(kIOHIDTransportUSBValue)) == 0) {
        is_usb = true;
    }

    SYSLOG("%s: start PID 0x%04x, %s, %s, build %s %s", getName(), (unsigned)hid_interface->getProductID(),
           dev_type == T4 ? "T4" : "U1", is_usb ? "USB" : "I2C", __DATE__, __TIME__);

    if (!is_usb) {
        hid_interface->setProperty("VoodooI2CServices Supported", kOSBooleanTrue);
    }

    if (hid_interface->isOpen()) {
        SYSLOG("%s: hid_interface already open, skipping", getName());
        hid_interface = nullptr;
        return false;
    }

    if (!hid_interface->open(this, 0, OSMemberFunctionCast(IOHIDInterface::InterruptReportAction, this, &AlpsHIDEventDriver::handleInterruptReport), nullptr)) {
        hid_interface = nullptr;
        return false;
    }

    OSString* prod = hid_interface->getProduct();
    strlcpy(name_buf, prod ? prod->getCStringNoCopy() : "ALPS", sizeof(name_buf));
    name = name_buf;

    bool initOk = false;
    switch (dev_type) {
        case T4:
            initOk = t4_device_init();
            break;
        case U1:
            initOk = u1_device_init();
            break;
    }

    if (!initOk) {
        SYSLOG("%s (%s): Device initialization failed", getName(), name ? name : "unknown");
        hid_interface->close(this);
        hid_interface = nullptr;
        return false;
    }

    publishMultitouchInterface();

    PMinit();
    hid_interface->joinPMtree(this);
    registerPowerDriver(this, VoodooI2CIOPMPowerStates, kVoodooI2CIOPMNumberPowerStates);

    return true;
}

bool AlpsHIDEventDriver::reinitDevice() {
    bool reinitOk = false;
    for (int attempt = 1; attempt <= 3 && !reinitOk; attempt++) {
        switch (dev_type) {
            case T4:
                reinitOk = t4_device_init();
                break;
            case U1:
                reinitOk = u1_device_init();
                break;
        }
        if (!reinitOk && attempt < 3) {
            SYSLOG("%s (%s): Wake reinit retry %d/3", getName(), name ? name : "unknown", attempt);
            IOSleep(20);
        }
    }
    return reinitOk;
}

void AlpsHIDEventDriver::onPollTimer(IOTimerEventSource* sender) {
    (void)sender;
    IOHIDInterface *iface = hid_interface;
    if (!poll_active || !awake || !ready || ignore_all || !iface || !poll_report) {
        poll_active = false;
        return;
    }

    uint64_t now_abs = 0, now_ns = 0;
    clock_get_uptime(&now_abs);
    absolutetime_to_nanoseconds(now_abs, &now_ns);

    if ((now_ns - key_time < max_after_typing) || (now_ns - last_touch_ns > 400000000ULL)) {
        poll_active = false;
        return;
    }

    UInt8 repId = (dev_type == U1) ? U1_ABSOLUTE_REPORT_ID : T4_INPUT_REPORT_ID;
    IOByteCount repLen = (dev_type == U1) ? sizeof(u1_input_report) : T4_INPUT_REPORT_LEN;
    poll_report->setLength(repLen);

    if (iface->getReport(poll_report, kIOHIDReportTypeInput, repId) == kIOReturnSuccess) {
        AbsoluteTime ts;
        clock_get_uptime(&ts);
        if (dev_type == U1) {
            u1_raw_event(ts, poll_report, kIOHIDReportTypeInput, repId);
        } else {
            t4_raw_event(ts, poll_report, kIOHIDReportTypeInput, repId);
        }
    }

    if (poll_active && poll_timer) {
        poll_timer->setTimeoutMS(10);
    }
}

void AlpsHIDEventDriver::onWakeTimer(IOTimerEventSource* sender) {
    (void)sender;
    reinit_pending = false;
    // A stray report can re-arm this timer right after setPowerState(0) cancelled it.
    // Running reinitDevice() while the I2C bus powers down fails with 0xe00002d5.
    if (!awake)
        return;
    SYSLOG("%s (%s): Post-wake timer firing (%s), reinitializing precision mode (fn_enabled=%d)",
           getName(), name ? name : "unknown", is_usb ? "USB" : "I2C", !ignore_all);
    uint64_t t0 = 0, t1 = 0;
    clock_get_uptime(&t0);
    bool ok = reinitDevice();
    clock_get_uptime(&t1);
    absolutetime_to_nanoseconds(t1 - t0, &t1);
    stat_last_reinit_ms = (UInt32)(t1 / 1000000ULL);
    ready = ok;
    if (ok) {
        stat_reinit_ok++;
        SYSLOG("%s (%s): Wake reinit ok in %u ms (attempt %u)", getName(), name ? name : "unknown", stat_last_reinit_ms, wake_retry_count + 1);
        needs_wake_reinit = false;
        wake_retry_count = 0;
    } else if (dev_type == T4 && wake_retry_count < 5 && wake_timer) {
        stat_reinit_fail++;
        wake_retry_count++;
        SYSLOG("%s (%s): Wake reinit failed, rescheduling (%u/5)", getName(), name ? name : "unknown", wake_retry_count);
        reinit_pending = true;
        wake_timer->setTimeoutMS(500 * wake_retry_count);
    } else {
        stat_reinit_fail++;
        SYSLOG("%s (%s): Wake reinit failed after %u ms, will retry on next input", getName(), name ? name : "unknown", stat_last_reinit_ms);
    }
    updateStats();
}

void AlpsHIDEventDriver::updateStats() {
    OSDictionary* d = OSDictionary::withCapacity(8);
    if (!d)
        return;
    const struct { const char* key; UInt32 val; } items[] = {
        {"SleepCount", stat_sleep}, {"WakeCount", stat_wake},
        {"ReinitOk", stat_reinit_ok}, {"ReinitFail", stat_reinit_fail},
        {"PollStarts", stat_poll_starts}, {"LastReinitMs", stat_last_reinit_ms},
    };
    for (const auto& it : items) {
        if (OSNumber* n = OSNumber::withNumber(it.val, 32)) {
            d->setObject(it.key, n);
            n->release();
        }
    }
    setProperty("DebugStats", d);
    d->release();
}

IOReturn AlpsHIDEventDriver::setPowerState(unsigned long whichState, IOService* whatDevice) {
    if (whatDevice != this)
        return kIOReturnInvalid;

    if (!whichState) {
        poll_active = false;
        if (poll_timer) {
            poll_timer->cancelTimeout();
        }
        if (wake_timer) {
            wake_timer->cancelTimeout();
        }
        if (awake) {
            awake = false;
            ready = false;
            reinit_pending = false;
            needs_wake_reinit = true;
            post_wake_i2c = false;
            last_hw_irq_ns = 0;
            memset(&inputMessage, 0, sizeof(inputMessage));
            memset(&spInputMessage, 0, sizeof(spInputMessage));
        }
        stat_sleep++;
        SYSLOG("%s (%s): Going to sleep", getName(), name ? name : "unknown");
    } else {
        if (!awake) {
            awake = true;
            needs_wake_reinit = true;
            reinit_pending = true;
            wake_retry_count = 0;
            stat_wake++;
            post_wake_i2c = !is_usb;
            last_hw_irq_ns = 0;
            SYSLOG("%s (%s): Awake (%s), scheduling async reinit", getName(), name ? name : "unknown", is_usb ? "USB" : "I2C");
            if (wake_timer) {
                wake_timer->cancelTimeout();
                wake_timer->setTimeoutMS(is_usb ? 60 : 150);
            }
        }
    }
    return kIOPMAckImplied;
}

UInt16 AlpsHIDEventDriver::t4_calc_check_sum(UInt8 *buffer, unsigned long offset, unsigned long length) {
    UInt16 sum1 = 0xFF, sum2 = 0xFF;
    unsigned long i = 0;

    if (offset + length >= 50)
        return 0;

    while (length > 0) {
        unsigned long tlen = length > 20 ? 20 : length;
        length -= tlen;

        do {
            sum1 += buffer[offset + i];
            sum2 += sum1;
            i++;
        } while (--tlen > 0);

        sum1 = (sum1 & 0xFF) + (sum1 >> 8);
        sum2 = (sum2 & 0xFF) + (sum2 >> 8);
    }

    sum1 = (sum1 & 0xFF) + (sum1 >> 8);
    sum2 = (sum2 & 0xFF) + (sum2 >> 8);

    return (sum2 << 8 | sum1);
}

IOReturn AlpsHIDEventDriver::publishMultitouchInterface() {
    setProperty("IOFBTransform", 0ull, 32);
    setProperty("VoodooInputSupported", kOSBooleanTrue);

    return kIOReturnSuccess;
}

void AlpsHIDEventDriver::handleStop(IOService* provider) {
    ready = false;

    poll_active = false;
    if (poll_timer) {
        poll_timer->cancelTimeout();
        if (work_loop) {
            work_loop->removeEventSource(poll_timer);
        }
        OSSafeReleaseNULL(poll_timer);
    }
    OSSafeReleaseNULL(poll_report);
    if (wake_timer) {
        wake_timer->cancelTimeout();
        if (work_loop) {
            work_loop->removeEventSource(wake_timer);
        }
        OSSafeReleaseNULL(wake_timer);
    }
    if (command_gate) {
        if (work_loop) {
            work_loop->removeEventSource(command_gate);
        }
        OSSafeReleaseNULL(command_gate);
    }
    OSSafeReleaseNULL(work_loop);

    if (client_lock)
        IOLockLock(client_lock);
    OSSafeReleaseNULL(voodooInputInstance);
    if (client_lock)
        IOLockUnlock(client_lock);

    if (client_lock) {
        IOLockFree(client_lock);
        client_lock = nullptr;
    }

    PMstop();
    super::handleStop(provider);
}

IOReturn AlpsHIDEventDriver::message(UInt32 type, IOService* provider, void* argument) {
    (void)provider;
    switch (type) {
        case kKeyboardGetTouchStatus: {
            if (argument) {
                bool* pResult = (bool*)argument;
                *pResult = !ignore_all;
            }
            break;
        }
        case kKeyboardSetTouchStatus: {
            if (argument) {
                bool enable = *((bool*)argument);
                if (enable == ignore_all) {
                    ignore_all = !enable;
                }
            }
            break;
        }
        case kKeyboardKeyPressTime: {
            if (argument) {
                key_time = *((uint64_t*)argument);
                DBGLOG("%s: keyPressed = %llu", getName(), key_time);
            }
            break;
        }
        case kIOMessageSystemHasPoweredOn: {
            SYSLOG("%s (%s): System powered on (%s) -> awake=%d, ready=%d, sp=%d, fn_enabled=%d",
                   getName(), name ? name : "unknown", is_usb ? "USB" : "I2C", awake, ready, has_sp, !ignore_all);
            break;
        }
    }

    return kIOReturnSuccess;
}

bool AlpsHIDEventDriver::init(OSDictionary *properties) {
    if (!super::init(properties))
        return false;

    if (!alpsLogHandle) {
        const char* bundleId = "com.baio1977.AlpsHID";
        if (OSString* bid = OSDynamicCast(OSString, getProperty("CFBundleIdentifier"))) {
            bundleId = bid->getCStringNoCopy();
        }
        alpsLogHandle = os_log_create(bundleId, "AlpsHID");
    }
    int dbgFlag = 0;
    alpsDebugEnabled = PE_parse_boot_argn("-alpshiddbg", &dbgFlag, sizeof(dbgFlag));
    alpsVerboseEnabled = PE_parse_boot_argn("-alpshidverbose", &dbgFlag, sizeof(dbgFlag));
    stat_sleep = stat_wake = stat_reinit_ok = stat_reinit_fail = stat_poll_starts = 0;
    stat_last_reinit_ms = 0;

    ready = false;
    ignore_all = false;
    awake = true;
    is_usb = false;
    has_sp = false;
    work_loop = nullptr;
    command_gate = nullptr;
    wake_timer = nullptr;
    poll_timer = nullptr;
    poll_report = nullptr;
    reinit_pending = false;
    wake_retry_count = 0;
    needs_wake_reinit = false;
    post_wake_i2c = false;
    poll_active = false;
    last_hw_irq_ns = 0;
    last_touch_ns = 0;
    client_lock = IOLockAlloc();
    if (!client_lock)
        return false;
    voodooInputInstance = nullptr;

    return true;
}

bool AlpsHIDEventDriver::willTerminate(IOService* provider, IOOptionBits options) {
    ready = false;
    awake = false;
    poll_active = false;
    if (poll_timer) {
        poll_timer->cancelTimeout();
    }
    if (wake_timer) {
        wake_timer->cancelTimeout();
    }

    if (hid_interface) {
        hid_interface->close(this);
        hid_interface = nullptr;
    }
    if (client_lock)
        IOLockLock(client_lock);
    OSSafeReleaseNULL(voodooInputInstance);
    if (client_lock)
        IOLockUnlock(client_lock);

    return super::willTerminate(provider, options);
}

void AlpsHIDEventDriver::t4_raw_event(AbsoluteTime timestamp, IOMemoryDescriptor *report, IOHIDReportType report_type, UInt32 report_id) {
    if (ignore_all || !ready || !report)
        return;

    uint64_t now_abs;
    clock_get_uptime(&now_abs);
    uint64_t now_ns;
    absolutetime_to_nanoseconds(now_abs, &now_ns);

    if (now_ns - key_time < max_after_typing)
        return;

    if (report_type != kIOHIDReportTypeInput)
        return;

    if (report_id != T4_INPUT_REPORT_ID)
        return;

    if (report->getLength() < T4_INPUT_REPORT_LEN)
        return;

    t4_input_report reportData = {};
    if (report->readBytes(0, &reportData, T4_INPUT_REPORT_LEN) != T4_INPUT_REPORT_LEN)
        return;

    unsigned int x, y;
    int contactCount = 0;

    for (int i = 0; i < MAX_TOUCHES; i++) {
        VoodooInputTransducer* transducer = &inputMessage.transducers[i];

        transducer->fingerType = (MT2FingerType)(kMT2FingerTypeIndexFinger + (i % 4));
        transducer->type = VoodooInputTransducerType::FINGER;
        transducer->secondaryId = i;

        x = (reportData.contact[i].x_hi << 8) | reportData.contact[i].x_lo;
        y = (reportData.contact[i].y_hi << 8) | reportData.contact[i].y_lo;
        y = 3060 - y + 255;

        bool isPalm = (reportData.contact[i].palm & 0x80) != 0;
        bool contactValid = (reportData.contact[i].palm > 0);

        if (isPalm) {
            transducer->fingerType = kMT2FingerTypePalm;
        }

        transducer->isValid = contactValid;
        transducer->timestamp = timestamp;
        transducer->supportsPressure = false;
        transducer->isPhysicalButtonDown = reportData.button;

        if (contactValid) {
            transducer->isTransducerActive = true;
            transducer->previousCoordinates = transducer->currentCoordinates;
            transducer->currentCoordinates.x = x;
            transducer->currentCoordinates.y = y;
            contactCount++;
        } else {
            transducer->isTransducerActive = false;
            transducer->currentCoordinates = transducer->previousCoordinates;
        }
    }

    if (contactCount > 0) {
        last_touch_ns = now_ns;
    }

    inputMessage.contact_count = contactCount;
    inputMessage.timestamp = timestamp;

    if (contactCount >= 4 || reportData.button) {
        UInt32 y_max = 0;
        int thumb_index = -1;
        for (int i = 0; i < MAX_TOUCHES; i++) {
            VoodooInputTransducer* inputTransducer = &inputMessage.transducers[i];
            if (inputTransducer->isValid && inputTransducer->fingerType != kMT2FingerTypePalm && inputTransducer->currentCoordinates.y >= y_max) {
                y_max = inputTransducer->currentCoordinates.y;
                thumb_index = i;
            }
        }
        if (thumb_index >= 0) {
            inputMessage.transducers[thumb_index].fingerType = kMT2FingerTypeThumb;
        }
    }

    sendToVoodooInput(kIOMessageVoodooInputMessage, &inputMessage, sizeof(VoodooInputEvent));
}

void AlpsHIDEventDriver::u1_raw_event(AbsoluteTime timestamp, IOMemoryDescriptor *report, IOHIDReportType report_type, UInt32 report_id) {
    if (!report)
        return;

    if (report_type == kIOHIDReportTypeInput && (report_id == 0 || report_id == U1_MOUSE_REPORT_ID)) {
        // Only schedule the post-wake reinit while awake: mouse reports that arrive during the
        // sleep transition must not re-arm wake_timer (see onWakeTimer).
        if (awake && needs_wake_reinit && !reinit_pending && wake_timer) {
            reinit_pending = true;
            wake_timer->setTimeoutMS(50);
        }
        return;
    }

    if (ignore_all || !ready)
        return;

    uint64_t now_abs;
    clock_get_uptime(&now_abs);
    uint64_t now_ns;
    absolutetime_to_nanoseconds(now_abs, &now_ns);
    VLOG("%s (%s): Receiving report: %u", getName(), name ? name : "unknown", report_id);

    if (now_ns - key_time < max_after_typing)
        return;

    if (report_type != kIOHIDReportTypeInput)
        return;

    if (report_id == U1_ABSOLUTE_REPORT_ID || report_id == U1_ABSOLUTE_REPORT_ID_SECD) {
        if (report->getLength() < sizeof(u1_input_report))
            return;

        u1_input_report reportData = {};
        if (report->readBytes(0, &reportData, sizeof(u1_input_report)) != sizeof(u1_input_report))
            return;
        VLOG("%s (%s): Getting touched", getName(), name ? name : "unknown");

        unsigned int x, y, z;
        int contactCount = 0;

        for (int i = 0; i < MAX_TOUCHES; i++) {
            VoodooInputTransducer* transducer = &inputMessage.transducers[i];

            transducer->type = VoodooInputTransducerType::FINGER;
            transducer->fingerType = (MT2FingerType)(kMT2FingerTypeIndexFinger + (i % 4));
            transducer->secondaryId = i;

            x = (reportData.contact[i].x_hi << 8) | reportData.contact[i].x_lo;
            y = (reportData.contact[i].y_hi << 8) | reportData.contact[i].y_lo;
            z = reportData.contact[i].z & 0x7F;

            bool contactValid = (z > 0);
            transducer->isValid = contactValid;
            transducer->timestamp = timestamp;
            transducer->supportsPressure = false;
            transducer->isPhysicalButtonDown = reportData.buttons;

            if (contactValid) {
                transducer->isTransducerActive = true;
                VLOG("%s (%s): Finger %i at (%u, %u)", getName(), name ? name : "unknown", i, x, y);
                transducer->previousCoordinates = transducer->currentCoordinates;
                transducer->currentCoordinates.x = x;
                transducer->currentCoordinates.y = y;
                contactCount++;
            } else {
                transducer->isTransducerActive = false;
                transducer->currentCoordinates = transducer->previousCoordinates;
            }
        }

        if (contactCount > 0) {
            last_touch_ns = now_ns;
        }
        inputMessage.contact_count = contactCount;
        inputMessage.timestamp = timestamp;

        if (contactCount >= 4 || reportData.buttons) {
            UInt32 y_max = 0;
            int thumb_index = -1;
            for (int i = 0; i < MAX_TOUCHES; i++) {
                VoodooInputTransducer* inputTransducer = &inputMessage.transducers[i];
                if (inputTransducer->isValid && inputTransducer->currentCoordinates.y >= y_max) {
                    y_max = inputTransducer->currentCoordinates.y;
                    thumb_index = i;
                }
            }
            if (thumb_index >= 0) {
                inputMessage.transducers[thumb_index].fingerType = kMT2FingerTypeThumb;
            }
        }

        sendToVoodooInput(kIOMessageVoodooInputMessage, &inputMessage, sizeof(VoodooInputEvent));

        if (has_sp) {
            spInputMessage.dx = 0;
            spInputMessage.dy = 0;
            spInputMessage.buttons = reportData.buttons & 0x07;
            spInputMessage.timestamp = timestamp;
            sendToVoodooInput(kIOMessageVoodooTrackpointMessage, &spInputMessage, sizeof(TrackpointReport));
        }
        return;
    }

    if (report_id == U1_SP_ABSOLUTE_REPORT_ID) {
        if (report->getLength() < sizeof(u1_sp_input_report))
            return;

        u1_sp_input_report reportData = {};
        if (report->readBytes(0, &reportData, sizeof(u1_sp_input_report)) != sizeof(u1_sp_input_report))
            return;
        VLOG("%s (%s): Trackpoint dx:%i, dy:%i", getName(), name ? name : "unknown", reportData.x, reportData.y);

        spInputMessage.dx = reportData.x;
        spInputMessage.dy = reportData.y;
        spInputMessage.buttons = reportData.buttons & 0x07;
        spInputMessage.timestamp = timestamp;
        sendToVoodooInput(kIOMessageVoodooTrackpointMessage, &spInputMessage, sizeof(TrackpointReport));
        return;
    }
}

bool AlpsHIDEventDriver::u1_device_init() {
    ready = false;

    if (!hid_interface) {
        SYSLOG("U1 init failed: hid_interface is null");
        return false;
    }

    UInt8 tmp = 0, dev_ctrl = 0, sen_line_num_x = 0, sen_line_num_y = 0;
    UInt8 pitch_x = 0, pitch_y = 0, resolution = 0;
    UInt32 physicalScale = 100;
    UInt32 physX = 0, physY = 0;
    alps_dev pri_data = {};
    IOReturn ret = kIOReturnSuccess;

    ret = u1_read_write_register(ADDRESS_U1_DEV_CTRL_1, &dev_ctrl, 0, true);
    if (ret != kIOReturnSuccess) {
        SYSLOG("%s (%s): Could not read device mode (0x%x)", getName(), name ? name : "unknown", ret);
        return false;
    }

    u1_read_write_register(ADDRESS_U1_DEV_CTRL_1, nullptr, dev_ctrl | U1_DISABLE_DEV, false);
    IOSleep(10);

    dev_ctrl &= ~U1_DISABLE_DEV;
    dev_ctrl |= U1_TP_ABS_MODE;

    ret = u1_read_write_register(ADDRESS_U1_DEV_CTRL_1, nullptr, dev_ctrl, false);
    if (ret != kIOReturnSuccess) {
        SYSLOG("%s (%s): Could not put device in absolute mode (0x%x)", getName(), name ? name : "unknown", ret);
        return false;
    }

    ret = u1_read_write_register(ADDRESS_U1_NUM_SENS_X, &sen_line_num_x, 0, true);
    if (ret != kIOReturnSuccess || sen_line_num_x < 2) {
        SYSLOG("%s (%s): Could not read sen_line_num_x (0x%x, val=%u)", getName(), name ? name : "unknown", ret, sen_line_num_x);
        return false;
    }

    ret = u1_read_write_register(ADDRESS_U1_NUM_SENS_Y, &sen_line_num_y, 0, true);
    if (ret != kIOReturnSuccess || sen_line_num_y < 2) {
        SYSLOG("%s (%s): Could not read sen_line_num_y (0x%x, val=%u)", getName(), name ? name : "unknown", ret, sen_line_num_y);
        return false;
    }

    ret = u1_read_write_register(ADDRESS_U1_PITCH_SENS_X, &pitch_x, 0, true);
    if (ret != kIOReturnSuccess) {
        SYSLOG("%s (%s): Could not read pitch_sens_x (0x%x)", getName(), name ? name : "unknown", ret);
        return false;
    }

    ret = u1_read_write_register(ADDRESS_U1_PITCH_SENS_Y, &pitch_y, 0, true);
    if (ret != kIOReturnSuccess) {
        SYSLOG("%s (%s): Could not read pitch_sens_y (0x%x)", getName(), name ? name : "unknown", ret);
        return false;
    }

    ret = u1_read_write_register(ADDRESS_U1_RESO_DWN_ABS, &resolution, 0, true);
    if (ret != kIOReturnSuccess || resolution == 0) {
        SYSLOG("%s (%s): Could not read absolute mode resolution (0x%x, val=%u)", getName(), name ? name : "unknown", ret, resolution);
        return false;
    }

    pri_data.x_active_len_mm = (pitch_x * (sen_line_num_x - 1));
    pri_data.y_active_len_mm = (pitch_y * (sen_line_num_y - 1));

    pri_data.x_max = (resolution << 2) * (sen_line_num_x - 1);
    pri_data.x_min = 1;
    pri_data.y_max = (resolution << 2) * (sen_line_num_y - 1);
    pri_data.y_min = 1;

    ret = u1_read_write_register(ADDRESS_U1_PAD_BTN, &tmp, 0, true);
    if (ret != kIOReturnSuccess) {
        SYSLOG("%s (%s): Could not read button info (0x%x)", getName(), name ? name : "unknown", ret);
        return false;
    }

    if ((tmp & 0x0F) == ((tmp & 0xF0) >> 4)) {
        pri_data.btn_cnt = (tmp & 0x0F);
    } else {
        pri_data.btn_cnt = 1;
    }

    ret = u1_read_write_register(ADDRESS_U1_DEVICE_TYP, &tmp, 0, true);
    if (ret != kIOReturnSuccess) {
        SYSLOG("%s (%s): Could not read device type (0x%x)", getName(), name ? name : "unknown", ret);
        return false;
    }

    has_sp = false;
    if (tmp & U1_DEVTYPE_SP_SUPPORT) {
        dev_ctrl |= U1_SP_ABS_MODE;
        ret = u1_read_write_register(ADDRESS_U1_DEV_CTRL_1, nullptr, dev_ctrl, false);
        if (ret != kIOReturnSuccess) {
            SYSLOG("%s (%s): Could not enable StickPointer mode (0x%x)", getName(), name ? name : "unknown", ret);
            return false;
        }
        ret = u1_read_write_register(ADDRESS_U1_SP_BTN, &pri_data.sp_btn_info, 0, true);
        if (ret != kIOReturnSuccess) {
            SYSLOG("%s (%s): Could not read StickPointer button info (0x%x)", getName(), name ? name : "unknown", ret);
            return false;
        }
        pri_data.has_sp = 1;
        has_sp = true;
    }



    OSNumber* scaleNum = OSDynamicCast(OSNumber, getProperty("PhysicalScale"));
    if (scaleNum != nullptr) {
        UInt32 val = scaleNum->unsigned32BitValue();
        if (val >= 50 && val <= 400)
            physicalScale = val;
    }

    UInt32 rawPhysX = pri_data.x_active_len_mm > 0 ? (pri_data.x_active_len_mm * 100) : 10000;
    UInt32 rawPhysY = pri_data.y_active_len_mm > 0 ? (pri_data.y_active_len_mm * 100) : 6000;
    physX = (rawPhysX * physicalScale) / 100;
    physY = (rawPhysY * physicalScale) / 100;

    SYSLOG("U1 init (%s, PID 0x%04x, %s): sens(%u x %u) pitch(%u x %u) res(%u) -> logical(%u x %u) phys(%u x %u [0.01mm], scale=%u%%) sp(%u)",
           name ? name : "ALPS", hid_interface->getProductID(), is_usb ? "USB" : "I2C",
           sen_line_num_x, sen_line_num_y, pitch_x, pitch_y, resolution,
           pri_data.x_max, pri_data.y_max, physX, physY, physicalScale, pri_data.has_sp);

    setProperty(VOODOO_INPUT_LOGICAL_MAX_X_KEY, pri_data.x_max, 32);
    setProperty(VOODOO_INPUT_LOGICAL_MAX_Y_KEY, pri_data.y_max, 32);
    setProperty(VOODOO_INPUT_PHYSICAL_MAX_X_KEY, physX, 32);
    setProperty(VOODOO_INPUT_PHYSICAL_MAX_Y_KEY, physY, 32);

    if (hid_interface) {
        IOBufferMemoryDescriptor* drain = IOBufferMemoryDescriptor::withCapacity(64, kIODirectionIn);
        if (drain) {
            hid_interface->getReport(drain, kIOHIDReportTypeInput, U1_ABSOLUTE_REPORT_ID);
            drain->release();
        }
    }

    ready = true;
    return true;
}

IOReturn AlpsHIDEventDriver::u1_read_write_register(UInt32 address, UInt8 *read_val, UInt8 write_val, bool read_flag) {
    if (!hid_interface)
        return kIOReturnNotReady;

    UInt8 check_sum;
    UInt8 input[U1_FEATURE_REPORT_LEN] = {};
    UInt8 readbuf[U1_FEATURE_REPORT_LEN] = {};
    IOReturn ret = kIOReturnSuccess;

    input[0] = U1_FEATURE_REPORT_ID;
    if (read_flag) {
        input[1] = U1_CMD_REGISTER_READ;
        input[6] = 0x00;
    } else {
        input[1] = U1_CMD_REGISTER_WRITE;
        input[6] = write_val;
    }

    put_unaligned_le32(address, input + 2);

    check_sum = U1_FEATURE_REPORT_LEN_ALL;
    for (int i = 0; i < U1_FEATURE_REPORT_LEN - 1; i++)
        check_sum += input[i];

    input[7] = check_sum;

    IOBufferMemoryDescriptor* report = IOBufferMemoryDescriptor::withBytes(input, U1_FEATURE_REPORT_LEN, kIODirectionInOut);
    if (!report)
        return kIOReturnNoMemory;

    ret = hid_interface->setReport(report, kIOHIDReportTypeFeature, U1_FEATURE_REPORT_ID);
    if (ret != kIOReturnSuccess) {
        report->release();
        return ret;
    }

    if (read_flag) {
        if (!read_val) {
            report->release();
            return kIOReturnBadArgument;
        }
        ret = hid_interface->getReport(report, kIOHIDReportTypeFeature, U1_FEATURE_REPORT_ID);
        if (ret == kIOReturnSuccess) {
            report->readBytes(0, readbuf, U1_FEATURE_REPORT_LEN);
            *read_val = readbuf[6];
        }
    }

    report->release();
    return ret;
}

IOReturn AlpsHIDEventDriver::t4_read_write_register(UInt32 address, UInt8 *read_val, UInt8 write_val, bool read_flag) {
    if (!hid_interface)
        return kIOReturnNotReady;

    UInt16 check_sum;
    UInt8 input[T4_FEATURE_REPORT_LEN] = {};
    UInt8 readbuf[T4_FEATURE_REPORT_LEN] = {};
    IOReturn ret = kIOReturnSuccess;

    input[0] = T4_FEATURE_REPORT_ID;
    if (read_flag) {
        input[1] = T4_CMD_REGISTER_READ;
        input[8] = 0x00;
    } else {
        input[1] = T4_CMD_REGISTER_WRITE;
        input[8] = write_val;
    }
    put_unaligned_le32(address, input + 2);
    input[6] = 1;
    input[7] = 0;

    check_sum = t4_calc_check_sum(input, 1, 8);
    input[9] = (UInt8)check_sum;
    input[10] = (UInt8)(check_sum >> 8);
    input[11] = 0;

    IOBufferMemoryDescriptor* report = IOBufferMemoryDescriptor::withBytes(input, T4_FEATURE_REPORT_LEN, kIODirectionInOut);
    if (!report)
        return kIOReturnNoMemory;

    ret = hid_interface->setReport(report, kIOHIDReportTypeFeature, T4_FEATURE_REPORT_ID);
    if (ret != kIOReturnSuccess) {
        report->release();
        return ret;
    }

    if (read_flag) {
        if (!read_val) {
            report->release();
            return kIOReturnBadArgument;
        }

        ret = hid_interface->getReport(report, kIOHIDReportTypeFeature, T4_FEATURE_REPORT_ID);
        if (ret != kIOReturnSuccess) {
            report->release();
            return ret;
        }

        report->readBytes(0, readbuf, T4_FEATURE_REPORT_LEN);

        UInt32 rd_address;
        UInt16 rd_size, rd_checksum;
        memcpy(&rd_address, &readbuf[6], sizeof(rd_address));
        memcpy(&rd_size, &readbuf[10], sizeof(rd_size));
        memcpy(&rd_checksum, &readbuf[13], sizeof(rd_checksum));

        if (rd_address != address) {
            SYSLOG("T4 read register address error (0x%x, 0x%x)", rd_address, address);
            report->release();
            return kIOReturnIOError;
        }

        if (rd_size != 1) {
            SYSLOG("T4 read register size error (0x%x)", rd_size);
            report->release();
            return kIOReturnIOError;
        }

        check_sum = t4_calc_check_sum(readbuf, 6, 7);
        if (rd_checksum != check_sum) {
            SYSLOG("T4 read register checksum error (0x%x, 0x%x)", rd_checksum, check_sum);
            report->release();
            return kIOReturnIOError;
        }

        *read_val = readbuf[12];
    }

    report->release();
    return ret;
}

void AlpsHIDEventDriver::put_unaligned_le32(uint32_t val, void *p) {
    __put_unaligned_le32(val, (uint8_t*)p);
}

void AlpsHIDEventDriver::__put_unaligned_le16(uint16_t val, uint8_t *p) {
    *p++ = val;
    *p++ = val >> 8;
}

void AlpsHIDEventDriver::__put_unaligned_le32(uint32_t val, uint8_t *p) {
    __put_unaligned_le16(val >> 16, p + 2);
    __put_unaligned_le16(val, p);
}

UInt16 AlpsHIDEventDriver::get_unaligned_le16(const void *p) {
    return __get_unaligned_le16((const UInt8 *)p);
}

UInt16 AlpsHIDEventDriver::__get_unaligned_le16(const UInt8 *p) {
    return p[0] | (p[1] << 8);
}

bool AlpsHIDEventDriver::handleOpen(IOService *forClient, IOOptionBits options, void *arg) {
    if (forClient && forClient->getProperty(VOODOO_INPUT_IDENTIFIER)) {
        if (client_lock)
            IOLockLock(client_lock);
        if (voodooInputInstance && voodooInputInstance != forClient) {
            if (client_lock)
                IOLockUnlock(client_lock);
            return false;
        }
        if (!voodooInputInstance) {
            voodooInputInstance = forClient;
            voodooInputInstance->retain();
        }
        if (client_lock)
            IOLockUnlock(client_lock);
        return true;
    }

    return super::handleOpen(forClient, options, arg);
}

void AlpsHIDEventDriver::handleClose(IOService *forClient, IOOptionBits options) {
    if (client_lock)
        IOLockLock(client_lock);
    if (forClient && forClient == voodooInputInstance) {
        OSSafeReleaseNULL(voodooInputInstance);
        if (client_lock)
            IOLockUnlock(client_lock);
        return;
    }
    if (client_lock)
        IOLockUnlock(client_lock);
    super::handleClose(forClient, options);
}
