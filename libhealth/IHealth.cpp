/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "libhealth_shim"

#include <aidl/android/hardware/health/BnHealthInfoCallback.h>
#include <aidl/android/hardware/health/IHealth.h>
#include <android/binder_auto_utils.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <android/hardware/health/2.1/IHealth.h>
#include <android/hardware/health/2.1/IHealthInfoCallback.h>
#include <hidl/HidlTransportSupport.h>
#include <log/log.h>

#include <algorithm>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace aidl_health = ::aidl::android::hardware::health;

namespace android::hardware::health {

using V1_0::BatteryHealth;
using V1_0::BatteryStatus;
using V2_0::DiskStats;
using V2_0::Result;
using V2_0::StorageInfo;
using V2_1::BatteryCapacityLevel;
using V2_1::HealthConfig;

namespace {

Result toResult(const ndk::ScopedAStatus& status) {
    if (status.isOk()) return Result::SUCCESS;

    switch (status.getExceptionCode()) {
        case EX_UNSUPPORTED_OPERATION:
            return Result::NOT_SUPPORTED;
        case EX_ILLEGAL_ARGUMENT:
            return Result::NOT_FOUND;
        case EX_SERVICE_SPECIFIC:
            if (status.getServiceSpecificError() == aidl_health::IHealth::STATUS_CALLBACK_DIED) {
                return Result::CALLBACK_DIED;
            }
            break;
    }

    ALOGE("Health HAL call failed: %s", status.getDescription().c_str());
    return Result::UNKNOWN;
}

BatteryHealth toHidl(aidl_health::BatteryHealth health) {
    // Values added after AIDL V1 do not exist in HIDL
    return health > aidl_health::BatteryHealth::COLD ? BatteryHealth::UNKNOWN
                                                     : static_cast<BatteryHealth>(health);
}

BatteryStatus toHidl(aidl_health::BatteryStatus status) {
    return static_cast<BatteryStatus>(status);
}

StorageInfo toHidl(const aidl_health::StorageInfo& in) {
    StorageInfo out = {};
    out.eol = in.eol;
    out.lifetimeA = in.lifetimeA;
    out.lifetimeB = in.lifetimeB;
    out.version = in.version;
    return out;
}

DiskStats toHidl(const aidl_health::DiskStats& in) {
    DiskStats out = {};
    out.reads = in.reads;
    out.readMerges = in.readMerges;
    out.readSectors = in.readSectors;
    out.readTicks = in.readTicks;
    out.writes = in.writes;
    out.writeMerges = in.writeMerges;
    out.writeSectors = in.writeSectors;
    out.writeTicks = in.writeTicks;
    out.ioInFlight = in.ioInFlight;
    out.ioTicks = in.ioTicks;
    out.ioInQueue = in.ioInQueue;
    return out;
}

template <typename Out, typename In>
hidl_vec<Out> toHidl(const std::vector<In>& in) {
    hidl_vec<Out> out(in.size());
    std::transform(in.begin(), in.end(), out.begin(),
                   [](const In& value) { return toHidl(value); });
    return out;
}

V2_1::HealthInfo toHidl(const aidl_health::HealthInfo& in) {
    V2_1::HealthInfo out = {};

    auto& v1 = out.legacy.legacy;
    v1.chargerAcOnline = in.chargerAcOnline;
    v1.chargerUsbOnline = in.chargerUsbOnline;
    v1.chargerWirelessOnline = in.chargerWirelessOnline;
    v1.maxChargingCurrent = in.maxChargingCurrentMicroamps;
    v1.maxChargingVoltage = in.maxChargingVoltageMicrovolts;
    v1.batteryStatus = toHidl(in.batteryStatus);
    v1.batteryHealth = toHidl(in.batteryHealth);
    v1.batteryPresent = in.batteryPresent;
    v1.batteryLevel = in.batteryLevel;
    v1.batteryVoltage = in.batteryVoltageMillivolts;
    v1.batteryTemperature = in.batteryTemperatureTenthsCelsius;
    v1.batteryCurrent = in.batteryCurrentMicroamps;
    v1.batteryCycleCount = in.batteryCycleCount;
    v1.batteryFullCharge = in.batteryFullChargeUah;
    v1.batteryChargeCounter = in.batteryChargeCounterUah;
    v1.batteryTechnology = in.batteryTechnology;

    out.legacy.batteryCurrentAverage = in.batteryCurrentAverageMicroamps;
    out.legacy.diskStats = toHidl<DiskStats>(in.diskStats);
    out.legacy.storageInfos = toHidl<StorageInfo>(in.storageInfos);

    out.batteryCapacityLevel = static_cast<BatteryCapacityLevel>(in.batteryCapacityLevel);
    out.batteryChargeTimeToFullNowSeconds = in.batteryChargeTimeToFullNowSeconds;
    out.batteryFullChargeDesignCapacityUah = in.batteryFullChargeDesignCapacityUah;
    return out;
}

// Passes AIDL health updates on to a HIDL callback.
class HealthInfoCallback : public aidl_health::BnHealthInfoCallback {
  public:
    explicit HealthInfoCallback(const sp<V2_0::IHealthInfoCallback>& callback)
        : mCallback(callback),
          mCallback_2_1(V2_1::IHealthInfoCallback::castFrom(callback).withDefault(nullptr)) {}

    ndk::ScopedAStatus healthInfoChanged(const aidl_health::HealthInfo& info) override {
        const V2_1::HealthInfo hidlInfo = toHidl(info);
        const auto ret = mCallback_2_1 != nullptr ? mCallback_2_1->healthInfoChanged_2_1(hidlInfo)
                                                  : mCallback->healthInfoChanged(hidlInfo.legacy);
        ALOGE_IF(!ret.isOk(), "healthInfoChanged failed: %s", ret.description().c_str());
        return ndk::ScopedAStatus::ok();
    }

  private:
    const sp<V2_0::IHealthInfoCallback> mCallback;
    const sp<V2_1::IHealthInfoCallback> mCallback_2_1;
};

// Implements the HIDL health interface in the caller's process on top of the AIDL service.
class Health : public V2_1::IHealth {
  public:
    static sp<Health> get(const std::string& name, bool wait) {
        const std::string instance = std::string(aidl_health::IHealth::descriptor) + "/" + name;
        if (wait && !AServiceManager_isDeclared(instance.c_str())) {
            ALOGE("%s is not declared", instance.c_str());
            return nullptr;
        }

        const ndk::SpAIBinder binder(wait ? AServiceManager_waitForService(instance.c_str())
                                          : AServiceManager_checkService(instance.c_str()));
        const auto service = aidl_health::IHealth::fromBinder(binder);
        if (service == nullptr) {
            ALOGE("Failed to get %s", instance.c_str());
            return nullptr;
        }

        // Callbacks and death notifications arrive on binder threads, which processes that only
        // use HIDL do not have
        ABinderProcess_startThreadPool();

        const sp<Health> health = new Health(service);
        // The cookie is freed by onUnlinked, including when linking fails
        if (AIBinder_linkToDeath(binder.get(), health->mDeathRecipient.get(),
                                 new wp<Health>(health)) != STATUS_OK) {
            ALOGE("Failed to link to death of %s", instance.c_str());
            return nullptr;
        }
        return health;
    }

    // Methods from ::android::hardware::health::V2_0::IHealth follow.
    Return<Result> registerCallback(const sp<V2_0::IHealthInfoCallback>& callback) override {
        if (callback == nullptr) return Result::SUCCESS;

        const auto aidlCallback = ndk::SharedRefBase::make<HealthInfoCallback>(callback);
        const Result result = toResult(mService->registerCallback(aidlCallback));
        if (result == Result::SUCCESS) {
            std::lock_guard lock(mLock);
            mCallbacks.emplace_back(callback, aidlCallback);
        }
        return result;
    }

    Return<Result> unregisterCallback(const sp<V2_0::IHealthInfoCallback>& callback) override {
        std::shared_ptr<HealthInfoCallback> aidlCallback;
        {
            std::lock_guard lock(mLock);
            const auto it = std::find_if(
                    mCallbacks.begin(), mCallbacks.end(),
                    [&](const auto& entry) { return interfacesEqual(entry.first, callback); });
            if (it == mCallbacks.end()) return Result::NOT_FOUND;
            aidlCallback = it->second;
            mCallbacks.erase(it);
        }
        return toResult(mService->unregisterCallback(aidlCallback));
    }

    Return<Result> update() override { return toResult(mService->update()); }

    Return<void> getChargeCounter(getChargeCounter_cb cb) override {
        return getValue(&aidl_health::IHealth::getChargeCounterUah, cb);
    }

    Return<void> getCurrentNow(getCurrentNow_cb cb) override {
        return getValue(&aidl_health::IHealth::getCurrentNowMicroamps, cb);
    }

    Return<void> getCurrentAverage(getCurrentAverage_cb cb) override {
        return getValue(&aidl_health::IHealth::getCurrentAverageMicroamps, cb);
    }

    Return<void> getCapacity(getCapacity_cb cb) override {
        return getValue(&aidl_health::IHealth::getCapacity, cb);
    }

    Return<void> getEnergyCounter(getEnergyCounter_cb cb) override {
        return getValue(&aidl_health::IHealth::getEnergyCounterNwh, cb);
    }

    Return<void> getChargeStatus(getChargeStatus_cb cb) override {
        auto status = aidl_health::BatteryStatus::UNKNOWN;
        const Result result = toResult(mService->getChargeStatus(&status));
        cb(result, toHidl(status));
        return Void();
    }

    Return<void> getStorageInfo(getStorageInfo_cb cb) override {
        std::vector<aidl_health::StorageInfo> infos;
        const Result result = toResult(mService->getStorageInfo(&infos));
        cb(result, toHidl<StorageInfo>(infos));
        return Void();
    }

    Return<void> getDiskStats(getDiskStats_cb cb) override {
        std::vector<aidl_health::DiskStats> stats;
        const Result result = toResult(mService->getDiskStats(&stats));
        cb(result, toHidl<DiskStats>(stats));
        return Void();
    }

    Return<void> getHealthInfo(getHealthInfo_cb cb) override {
        aidl_health::HealthInfo info;
        const Result result = toResult(mService->getHealthInfo(&info));
        cb(result, toHidl(info).legacy);
        return Void();
    }

    // Methods from ::android::hardware::health::V2_1::IHealth follow.
    Return<void> getHealthConfig(getHealthConfig_cb cb) override {
        cb(Result::NOT_SUPPORTED, {});
        return Void();
    }

    Return<void> getHealthInfo_2_1(getHealthInfo_2_1_cb cb) override {
        aidl_health::HealthInfo info;
        const Result result = toResult(mService->getHealthInfo(&info));
        cb(result, toHidl(info));
        return Void();
    }

    Return<void> shouldKeepScreenOn(shouldKeepScreenOn_cb cb) override {
        cb(Result::NOT_SUPPORTED, false);
        return Void();
    }

    // Methods from ::android::hidl::base::V1_0::IBase follow.
    Return<bool> linkToDeath(const sp<hidl_death_recipient>& recipient, uint64_t cookie) override {
        if (recipient == nullptr) return false;

        std::lock_guard lock(mLock);
        if (mDied) return false;
        mRecipients.emplace_back(recipient, cookie);
        return true;
    }

    Return<bool> unlinkToDeath(const sp<hidl_death_recipient>& recipient) override {
        std::lock_guard lock(mLock);
        const auto it = std::find_if(mRecipients.begin(), mRecipients.end(),
                                     [&](const auto& entry) { return entry.first == recipient; });
        if (it == mRecipients.end()) return false;
        mRecipients.erase(it);
        return true;
    }

  private:
    explicit Health(const std::shared_ptr<aidl_health::IHealth>& service)
        : mService(service), mDeathRecipient(AIBinder_DeathRecipient_new(onBinderDied)) {
        AIBinder_DeathRecipient_setOnUnlinked(mDeathRecipient.get(), onBinderUnlinked);
    }

    static void onBinderDied(void* cookie) {
        if (const sp<Health> health = static_cast<wp<Health>*>(cookie)->promote()) {
            health->serviceDied();
        }
    }

    static void onBinderUnlinked(void* cookie) { delete static_cast<wp<Health>*>(cookie); }

    void serviceDied() {
        std::vector<std::pair<sp<hidl_death_recipient>, uint64_t>> recipients;
        {
            std::lock_guard lock(mLock);
            mDied = true;
            recipients.swap(mRecipients);
        }
        // Recipients may call back into this object, so do not hold the lock
        for (const auto& [recipient, cookie] : recipients) {
            recipient->serviceDied(cookie, wp<::android::hidl::base::V1_0::IBase>(this));
        }
    }

    template <typename T, typename Callback>
    Return<void> getValue(ndk::ScopedAStatus (aidl_health::IHealth::*getter)(T*),
                          const Callback& cb) {
        T value = 0;
        const Result result = toResult((mService.get()->*getter)(&value));
        cb(result, value);
        return Void();
    }

    const std::shared_ptr<aidl_health::IHealth> mService;
    const ndk::ScopedAIBinder_DeathRecipient mDeathRecipient;

    std::mutex mLock;
    bool mDied = false;
    std::vector<std::pair<sp<V2_0::IHealthInfoCallback>, std::shared_ptr<HealthInfoCallback>>>
            mCallbacks;
    std::vector<std::pair<sp<hidl_death_recipient>, uint64_t>> mRecipients;
};

}  // namespace

// These take precedence over the getters in android.hardware.health@2.x.so for blobs that have
// this library as their first dependency.

sp<V2_0::IHealth> V2_0::IHealth::getService(const std::string& serviceName, const bool) {
    return Health::get(serviceName, true);
}

sp<V2_0::IHealth> V2_0::IHealth::tryGetService(const std::string& serviceName, const bool) {
    return Health::get(serviceName, false);
}

sp<V2_1::IHealth> V2_1::IHealth::getService(const std::string& serviceName, const bool) {
    return Health::get(serviceName, true);
}

sp<V2_1::IHealth> V2_1::IHealth::tryGetService(const std::string& serviceName, const bool) {
    return Health::get(serviceName, false);
}

}  // namespace android::hardware::health
