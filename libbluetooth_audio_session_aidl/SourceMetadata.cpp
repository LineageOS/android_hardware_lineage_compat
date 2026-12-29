/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include <aidl/android/hardware/audio/common/SourceMetadata.h>

#include <optional>
#include <string>
#include <vector>

namespace common = aidl::android::hardware::audio::common;
namespace types = aidl::android::media::audio::common;

namespace legacy {

// android.hardware.audio.common V4 and older, without codecProvenance.
struct PlaybackTrackMetadata {
    types::AudioUsage usage;
    types::AudioContentType contentType;
    float gain;
    types::AudioChannelLayout channelMask;
    std::optional<types::AudioDevice> sourceDevice;
    std::vector<std::string> tags;
};

struct SourceMetadata {
    std::vector<PlaybackTrackMetadata> tracks;
};

#ifdef __LP64__
static_assert(sizeof(PlaybackTrackMetadata) == 120);
#endif

}  // namespace legacy

extern bool updateCurrentSourceMetadata(void* session, const common::SourceMetadata& metadata) asm(
        "_ZN4aidl7android8hardware9bluetooth5audio21BluetoothAudioSession20UpdateSourceMetadata"
        "ERKNS1_5audio6common14SourceMetadataE");

extern bool updateLegacySourceMetadataV4(void* session, const legacy::SourceMetadata& metadata) asm(
        "_ZN4aidl7android8hardware9bluetooth5audio21BluetoothAudioSession20UpdateSourceMetadaV4"
        "ERKNS1_5audio6common14SourceMetadataE");

bool updateLegacySourceMetadataV4(void* session, const legacy::SourceMetadata& metadata) {
    common::SourceMetadata current;
    current.tracks.reserve(metadata.tracks.size());
    for (const auto& track : metadata.tracks) {
        auto& out = current.tracks.emplace_back();
        out.usage = track.usage;
        out.contentType = track.contentType;
        out.gain = track.gain;
        out.channelMask = track.channelMask;
        out.sourceDevice = track.sourceDevice;
        out.tags = track.tags;
    }
    return updateCurrentSourceMetadata(session, current);
}
