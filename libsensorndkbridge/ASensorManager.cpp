/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

struct ASensorManager {
    static ASensorManager* sInstance;
};

extern "C" ASensorManager* ASensorManager_getCurInstance() {
    return ASensorManager::sInstance;
}
