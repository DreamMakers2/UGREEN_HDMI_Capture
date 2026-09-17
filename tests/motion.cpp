// SPDX-License-Identifier: GPL-2.0-or-later
// Deterministic synthetic coverage for native/motion.cpp.

#include "../native/motion.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <vector>

#include <opencv2/imgproc.hpp>

namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 180;
constexpr double kFrameTime = 1.0 / 30.0;

float wrap_angle(float angle)
{
    while (angle > static_cast<float>(CV_PI))
        angle -= 2.0F * static_cast<float>(CV_PI);
    while (angle < -static_cast<float>(CV_PI))
        angle += 2.0F * static_cast<float>(CV_PI);
    return angle;
}

UgreenMotionConfig config(uint64_t generation = 1)
{
    UgreenMotionConfig value = {};
    value.enabled = 1;
    value.strength = 1.0F;
    value.smoothing_seconds = 0.5F;
    value.max_margin = 0.25F;
    value.reset_generation = generation;
    return value;
}

cv::Mat texture(uint64_t seed)
{
    cv::Mat image(kHeight, kWidth, CV_8UC1);
    cv::RNG random(seed);
    random.fill(image, cv::RNG::UNIFORM, 20, 230);
    for (int y = 12; y < kHeight; y += 24) {
        for (int x = 12; x < kWidth; x += 24)
            cv::circle(image, {x, y}, 4, cv::Scalar((x * 7 + y * 11) % 255), -1);
    }
    return image;
}

cv::Mat transform(const cv::Mat &source, double rotation_degrees, double scale,
                  double translate_x, double translate_y)
{
    const double radians = rotation_degrees * CV_PI / 180.0;
    const double cosine = std::cos(radians) * scale;
    const double sine = std::sin(radians) * scale;
    const double center_x = kWidth / 2.0;
    const double center_y = kHeight / 2.0;
    cv::Mat matrix(2, 3, CV_64F);
    matrix.at<double>(0, 0) = cosine;
    matrix.at<double>(0, 1) = sine;
    matrix.at<double>(0, 2) =
        (1.0 - cosine) * center_x - sine * center_y + translate_x;
    matrix.at<double>(1, 0) = -sine;
    matrix.at<double>(1, 1) = cosine;
    matrix.at<double>(1, 2) =
        sine * center_x + (1.0 - cosine) * center_y + translate_y;
    cv::Mat destination;
    cv::warpAffine(source, destination, matrix, source.size(), cv::INTER_LINEAR,
                   cv::BORDER_REFLECT);
    return destination;
}

UgreenMotionResult process(UgreenMotion *motion, const cv::Mat &image, double timestamp,
                           const UgreenMotionConfig &settings)
{
    return ugreen_motion_process(motion, image.ptr<uint8_t>(), image.cols, image.rows,
                                 static_cast<int>(image.step), timestamp, &settings);
}

cv::Mat split_translation(const cv::Mat &source, float left_shift, float right_shift)
{
    cv::Mat map_x(kHeight, kWidth, CV_32FC1);
    cv::Mat map_y(kHeight, kWidth, CV_32FC1);
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            map_x.at<float>(y, x) = x - (x < kWidth / 2 ? left_shift : right_shift);
            map_y.at<float>(y, x) = static_cast<float>(y);
        }
    }
    cv::Mat destination;
    cv::remap(source, destination, map_x, map_y, cv::INTER_LINEAR, cv::BORDER_REFLECT);
    return destination;
}

void known_shift_roll_and_composed_correction()
{
    UgreenMotion *motion = ugreen_motion_create();
    assert(motion);
    const UgreenMotionConfig settings = config();
    const cv::Mat source = texture(123);
    process(motion, source, 0.0, settings);

    const UgreenMotionResult shift = process(
        motion, transform(source, 0.0, 1.0, 5.0, -3.0), kFrameTime, settings);
    assert(shift.valid);
    assert(std::abs(shift.translation_x * kWidth + 5.0F) < 1.0F);
    assert(std::abs(shift.translation_y * kHeight - 3.0F) < 1.0F);

    // The second offset is absolute relative to the source.  The returned
    // correction must compose the two inter-frame motions and retain the
    // opposite (stabilizing) sign rather than merely report the last delta.
    const UgreenMotionResult composed = process(
        motion, transform(source, 0.0, 1.0, 10.0, -6.0), 2.0 * kFrameTime, settings);
    assert(composed.valid);
    assert(composed.translation_x * kWidth < -8.0F);
    assert(composed.translation_y * kHeight > 4.5F);

    ugreen_motion_destroy(motion);
    motion = ugreen_motion_create();
    assert(motion);
    process(motion, source, 0.0, settings);
    const UgreenMotionResult roll = process(
        motion, transform(source, 3.0, 1.0, 0.0, 0.0), kFrameTime, settings);
    assert(roll.valid);
    // OpenCV's positive visual rotation has a negative y-down affine angle;
    // the stabilizing counter-rotation is therefore positive in this API.
    assert(std::abs(roll.roll_radians - 3.0F * static_cast<float>(CV_PI / 180.0)) < 0.02F);
    // A pure rotation around image center must not acquire the origin-based
    // translation that an affine matrix has when expressed at the top left.
    assert(std::abs(roll.translation_x * kWidth) < 0.5F);
    assert(std::abs(roll.translation_y * kHeight) < 0.5F);
    ugreen_motion_destroy(motion);
}

void mixed_roll_translation_corrects_the_composed_trajectory()
{
    UgreenMotion *motion = ugreen_motion_create();
    assert(motion);
    UgreenMotionConfig settings = config();
    // Keep the desired trajectory effectively fixed for this test, making a
    // full-strength correction the inverse of the known composed motion.
    settings.smoothing_seconds = 100.0F;
    const cv::Mat source = texture(654);
    process(motion, source, 0.0, settings);
    const UgreenMotionResult first = process(
        motion, transform(source, 2.0, 1.0, 4.0, -3.0), kFrameTime, settings);
    assert(first.valid);
    const UgreenMotionResult correction = process(
        motion, transform(source, 5.0, 1.0, 10.0, -6.0), 2.0 * kFrameTime, settings);
    assert(correction.valid);

    // transform() uses OpenCV's y-down convention, whose visual +5 degree
    // matrix has a -5 degree affine angle.  Compose the returned correction
    // with the source-to-current pose: it must recover the fixed trajectory.
    const float pose_angle = -5.0F * static_cast<float>(CV_PI / 180.0);
    const float correction_cosine = std::cos(correction.roll_radians);
    const float correction_sine = std::sin(correction.roll_radians);
    const float corrected_x = correction_cosine * 10.0F - correction_sine * -6.0F +
                              correction.translation_x * kWidth;
    const float corrected_y = correction_sine * 10.0F + correction_cosine * -6.0F +
                              correction.translation_y * kHeight;
    assert(std::abs(wrap_angle(correction.roll_radians + pose_angle)) < 0.005F);
    assert(std::hypot(corrected_x, corrected_y) < 0.2F);
    ugreen_motion_destroy(motion);
}

void scale_is_not_applied_as_roll_or_zoom()
{
    UgreenMotion *motion = ugreen_motion_create();
    assert(motion);
    const UgreenMotionConfig settings = config();
    const cv::Mat source = texture(456);
    process(motion, source, 0.0, settings);
    const UgreenMotionResult scale_only = process(
        motion, transform(source, 0.0, 1.004, 0.0, 0.0), kFrameTime, settings);
    assert(scale_only.valid);
    assert(std::abs(scale_only.translation_x * kWidth) < 0.8F);
    assert(std::abs(scale_only.translation_y * kHeight) < 0.8F);
    assert(std::abs(scale_only.roll_radians) < 0.01F);

    // Change scale again while adding a real camera translation.  The rigid
    // correction must retain that translation without treating scale as roll
    // or a zoom correction.
    const UgreenMotionResult translated_scale = process(
        motion, transform(source, 0.0, 1.008, 3.0, -2.0), 2.0 * kFrameTime, settings);
    assert(translated_scale.valid);
    assert(translated_scale.translation_x * kWidth < -1.8F);
    assert(translated_scale.translation_y * kHeight > 1.2F);
    assert(std::abs(translated_scale.roll_radians) < 0.01F);
    ugreen_motion_destroy(motion);
}

void cuts_and_low_texture_reset_without_false_static_cut()
{
    UgreenMotion *motion = ugreen_motion_create();
    assert(motion);
    const UgreenMotionConfig settings = config();
    process(motion, texture(1), 0.0, settings);
    const UgreenMotionResult cut = process(motion, texture(999), kFrameTime, settings);
    assert(cut.scene_cut);
    assert(!cut.valid);
    ugreen_motion_destroy(motion);

    motion = ugreen_motion_create();
    assert(motion);
    cv::Mat flat(kHeight, kWidth, CV_8UC1, cv::Scalar(90));
    process(motion, flat, 0.0, settings);
    const UgreenMotionResult low_texture = process(motion, flat, kFrameTime, settings);
    assert(!low_texture.valid);
    assert(!low_texture.scene_cut);
    assert(low_texture.track_count < 20);
    assert(low_texture.inlier_count == 0);
    assert(low_texture.inlier_ratio == 0.0F);
    assert(low_texture.median_reprojection_error < 0.0F);
    ugreen_motion_destroy(motion);
}

void failure_metrics_distinguish_consensus_from_rigid_reprojection()
{
    const UgreenMotionConfig settings = config();
    const cv::Mat source = texture(2468);

    UgreenMotion *motion = ugreen_motion_create();
    assert(motion);
    process(motion, source, 0.0, settings);
    const UgreenMotionResult split = process(
        motion, split_translation(source, 7.0F, -7.0F), kFrameTime, settings);
    // Two opposing halves leave plenty of LK tracks but no dominant rigid
    // camera transform.  This specifically exercises the inlier-ratio gate.
    assert(!split.valid);
    assert(split.track_count >= 20);
    assert(split.inlier_count > 0);
    assert(split.inlier_ratio < 0.6F);
    assert(split.median_reprojection_error >= 0.0F);
    ugreen_motion_destroy(motion);

    motion = ugreen_motion_create();
    assert(motion);
    process(motion, source, 0.0, settings);
    const UgreenMotionResult scale = process(
        motion, transform(source, 0.0, 1.03, 0.0, 0.0), kFrameTime, settings);
    // RANSAC accepts its scale model, then the estimator deliberately removes
    // scale.  Its rigid residual must expose why that frame is not usable.
    assert(!scale.valid);
    assert(scale.track_count >= 20);
    assert(scale.inlier_ratio >= 0.6F);
    assert(scale.median_reprojection_error > 1.5F);
    ugreen_motion_destroy(motion);
}

void pan_adaptation_keeps_jitter_smooth_and_follows_sustained_motion()
{
    UgreenMotion *motion = ugreen_motion_create();
    assert(motion);
    const UgreenMotionConfig settings = config();
    const cv::Mat source = texture(789);
    process(motion, source, 0.0, settings);
    UgreenMotionResult pan = {};
    for (int frame = 1; frame <= 12; ++frame)
        pan = process(motion, transform(source, 0.0, 1.0, 2.0 * frame, 0.0),
                      frame * kFrameTime, settings);
    assert(pan.valid);
    assert(std::abs(pan.translation_x * kWidth) < 0.8F);
    ugreen_motion_destroy(motion);

    motion = ugreen_motion_create();
    assert(motion);
    process(motion, source, 0.0, settings);
    float largest_correction = 0.0F;
    for (int frame = 1; frame <= 10; ++frame) {
        const double x = (frame & 1) ? 2.0 : -2.0;
        const UgreenMotionResult jitter = process(
            motion, transform(source, 0.0, 1.0, x, 0.0), frame * kFrameTime, settings);
        assert(jitter.valid);
        largest_correction = std::max(largest_correction,
                                      std::abs(jitter.translation_x * kWidth));
    }
    assert(largest_correction > 0.75F);
    ugreen_motion_destroy(motion);
}

void sixty_fps_and_variable_dt_follow_real_time_motion()
{
    const cv::Mat source = texture(97531);
    const UgreenMotionConfig settings = config();
    UgreenMotion *motion = ugreen_motion_create();
    assert(motion);
    process(motion, source, 0.0, settings);
    UgreenMotionResult sixty_fps = {};
    for (int frame = 1; frame <= 120; ++frame) {
        sixty_fps = process(motion, transform(source, 0.0, 1.0, frame, 0.0),
                             frame / 60.0, settings);
        assert(sixty_fps.valid);
    }
    assert(std::abs(sixty_fps.translation_x * kWidth) < 0.8F);
    ugreen_motion_destroy(motion);

    motion = ugreen_motion_create();
    assert(motion);
    process(motion, source, 0.0, settings);
    const double intervals[] = {1.0 / 60.0, 1.0 / 24.0, 1.0 / 50.0, 1.0 / 30.0,
                                1.0 / 55.0, 1.0 / 27.0, 1.0 / 60.0};
    double timestamp = 0.0;
    UgreenMotionResult variable = {};
    for (int frame = 0; frame < 56; ++frame) {
        timestamp += intervals[frame % (sizeof(intervals) / sizeof(intervals[0]))];
        variable = process(motion, transform(source, 0.0, 1.0, 60.0 * timestamp, 0.0),
                           timestamp, settings);
        assert(variable.valid);
    }
    assert(std::abs(variable.translation_x * kWidth) < 0.8F);
    ugreen_motion_destroy(motion);
}

void profile_320x180_analysis()
{
    constexpr int frames = 600;
    const cv::Mat source = texture(112358);
    std::vector<cv::Mat> sequence;
    sequence.reserve(frames);
    for (int frame = 0; frame < frames; ++frame) {
        const double x = 3.0 * std::sin(frame * 0.17);
        const double y = 2.0 * std::cos(frame * 0.11);
        sequence.push_back(transform(source, 0.0, 1.0, x, y));
    }

    UgreenMotion *motion = ugreen_motion_create();
    assert(motion);
    const UgreenMotionConfig settings = config(88);
    process(motion, sequence.front(), 0.0, settings);
    std::vector<double> milliseconds;
    milliseconds.reserve(frames - 1);
    for (int frame = 1; frame < frames; ++frame) {
        const auto start = std::chrono::steady_clock::now();
        const UgreenMotionResult result = process(
            motion, sequence[frame], frame / 60.0, settings);
        const auto finish = std::chrono::steady_clock::now();
        assert(result.valid);
        milliseconds.push_back(std::chrono::duration<double, std::milli>(finish - start).count());
    }
    std::sort(milliseconds.begin(), milliseconds.end());
    double total = 0.0;
    for (double value : milliseconds)
        total += value;
    const size_t p95_index = static_cast<size_t>(std::ceil(milliseconds.size() * 0.95)) - 1;
    std::cout << std::fixed << std::setprecision(3)
              << "motion analysis 320x180 synthetic 60fps: mean="
              << total / milliseconds.size() << "ms p95=" << milliseconds[p95_index]
              << "ms (" << milliseconds.size() << " frames)\n";
    ugreen_motion_destroy(motion);
}

void reset_generation_and_disabled_strength_are_identity()
{
    UgreenMotion *motion = ugreen_motion_create();
    assert(motion);
    const cv::Mat source = texture(321);
    UgreenMotionConfig settings = config(7);
    process(motion, source, 0.0, settings);
    const UgreenMotionResult moving = process(
        motion, transform(source, 0.0, 1.0, 4.0, 0.0), kFrameTime, settings);
    assert(moving.valid && std::abs(moving.translation_x) > 0.005F);

    settings.reset_generation++;
    const UgreenMotionResult reset = process(
        motion, transform(source, 0.0, 1.0, 4.0, 0.0), 2.0 * kFrameTime, settings);
    assert(reset.translation_x == 0.0F && reset.translation_y == 0.0F &&
           reset.roll_radians == 0.0F);

    settings.strength = 0.0F;
    const UgreenMotionResult disabled = process(
        motion, transform(source, 0.0, 1.0, 8.0, 0.0), 3.0 * kFrameTime, settings);
    assert(disabled.translation_x == 0.0F && disabled.translation_y == 0.0F &&
           disabled.roll_radians == 0.0F);
    ugreen_motion_destroy(motion);
}

} // namespace

int main()
{
    known_shift_roll_and_composed_correction();
    mixed_roll_translation_corrects_the_composed_trajectory();
    scale_is_not_applied_as_roll_or_zoom();
    cuts_and_low_texture_reset_without_false_static_cut();
    failure_metrics_distinguish_consensus_from_rigid_reprojection();
    pan_adaptation_keeps_jitter_smooth_and_follows_sustained_motion();
    sixty_fps_and_variable_dt_follow_real_time_motion();
    reset_generation_and_disabled_strength_are_identity();
    profile_320x180_analysis();
    std::cout << "motion tests passed\n";
    return 0;
}
