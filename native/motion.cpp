/* SPDX-License-Identifier: GPL-2.0-or-later */
/* See motion.h for licensing and API details. */

#include "motion.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <utility>
#include <vector>

#include <opencv2/calib3d.hpp>
#include <opencv2/core/version.hpp>
#if CV_VERSION_MAJOR >= 5
#include <opencv2/features.hpp>
#endif
#include <opencv2/imgproc.hpp>
#include <opencv2/video/tracking.hpp>

namespace {

constexpr int kMinimumTracks = 20;
constexpr float kMinimumInlierRatio = 0.6F;
constexpr float kMaximumMedianReprojectionError = 1.5F;
constexpr double kMaximumTimestampGapSeconds = 1.0;
constexpr double kSceneDifferenceThreshold = 35.0;
constexpr float kMaximumConfidentTrackingError = 45.0F;
constexpr float kPi = 3.14159265358979323846F;

UgreenMotionResult identity_result()
{
    UgreenMotionResult result = {};
    result.median_reprojection_error = -1.0F;
    return result;
}

float clamp(float value, float low, float high)
{
    return std::max(low, std::min(value, high));
}

float median(std::vector<float> values)
{
    if (values.empty())
        return std::numeric_limits<float>::infinity();
    const size_t middle = values.size() / 2;
    std::nth_element(values.begin(), values.begin() + middle, values.end());
    const float upper = values[middle];
    if ((values.size() & 1U) != 0U)
        return upper;
    std::nth_element(values.begin(), values.begin() + middle - 1, values.end());
    return (upper + values[middle - 1]) * 0.5F;
}

float wrapped_angle(float angle)
{
    while (angle > kPi)
        angle -= 2.0F * kPi;
    while (angle < -kPi)
        angle += 2.0F * kPi;
    return angle;
}

} // namespace

struct UgreenMotion {
    cv::Mat previous;
    bool have_previous = false;
    bool have_generation = false;
    uint64_t generation = 0;
    double previous_timestamp = 0.0;

    // Camera trajectory in analysis-image pixels/radians and its causal
    // low-pass version.  Their difference is the image correction.
    float pose_x = 0.0F;
    float pose_y = 0.0F;
    float pose_roll = 0.0F;
    float smooth_x = 0.0F;
    float smooth_y = 0.0F;
    float smooth_roll = 0.0F;

    cv::Point2f last_increment = {0.0F, 0.0F};
    float pan_seconds = 0.0F;

    void clear_trajectory()
    {
        pose_x = pose_y = pose_roll = 0.0F;
        smooth_x = smooth_y = smooth_roll = 0.0F;
        last_increment = {0.0F, 0.0F};
        pan_seconds = 0.0F;
    }

    void set_reference(const cv::Mat &current, double timestamp)
    {
        previous = current.clone();
        have_previous = true;
        previous_timestamp = timestamp;
    }
};

extern "C" UgreenMotion *ugreen_motion_create(void)
{
    return new (std::nothrow) UgreenMotion();
}

extern "C" void ugreen_motion_destroy(UgreenMotion *motion)
{
    delete motion;
}

extern "C" UgreenMotionResult ugreen_motion_process(UgreenMotion *motion,
                                                       const uint8_t *gray,
                                                       int width,
                                                       int height,
                                                       int stride,
                                                       double timestamp_seconds,
                                                       const UgreenMotionConfig *config)
{
    UgreenMotionResult result = identity_result();
    if (!motion || !gray || width <= 0 || height <= 0 || stride < width ||
        !std::isfinite(timestamp_seconds))
        return result;

    const UgreenMotionConfig defaults = {};
    const UgreenMotionConfig &requested = config ? *config : defaults;
    const float strength = clamp(requested.strength, 0.0F, 1.0F);
    const float smoothing_seconds = std::max(0.0F, requested.smoothing_seconds);

    try {
        const cv::Mat current(height, width, CV_8UC1,
                              const_cast<uint8_t *>(gray), static_cast<size_t>(stride));

        if (!motion->have_generation || motion->generation != requested.reset_generation) {
            motion->generation = requested.reset_generation;
            motion->have_generation = true;
            motion->clear_trajectory();
            motion->set_reference(current, timestamp_seconds);
            return result;
        }

        if (!requested.enabled || strength == 0.0F) {
            motion->clear_trajectory();
            motion->set_reference(current, timestamp_seconds);
            return result;
        }

        if (!motion->have_previous || motion->previous.cols != width ||
            motion->previous.rows != height) {
            motion->clear_trajectory();
            motion->set_reference(current, timestamp_seconds);
            return result;
        }

        const double dt = timestamp_seconds - motion->previous_timestamp;
        if (!(dt > 0.0) || dt > kMaximumTimestampGapSeconds) {
            motion->clear_trajectory();
            motion->set_reference(current, timestamp_seconds);
            return result;
        }

        cv::Mat difference;
        cv::absdiff(motion->previous, current, difference);
        const double image_difference = cv::mean(difference)[0];

        std::vector<cv::Point2f> source_points;
        cv::goodFeaturesToTrack(motion->previous, source_points, 180, 0.01, 6.0,
                                cv::noArray(), 3, false, 0.04);
        if (source_points.size() < kMinimumTracks) {
            result.track_count = static_cast<int>(source_points.size());
            result.scene_cut = image_difference > kSceneDifferenceThreshold;
            motion->clear_trajectory();
            motion->set_reference(current, timestamp_seconds);
            return result;
        }

        std::vector<cv::Point2f> destination_points;
        std::vector<uchar> tracking_status;
        std::vector<float> tracking_error;
        cv::calcOpticalFlowPyrLK(motion->previous, current, source_points,
                                 destination_points, tracking_status, tracking_error,
                                 cv::Size(21, 21), 3,
                                 cv::TermCriteria(cv::TermCriteria::COUNT |
                                                      cv::TermCriteria::EPS,
                                                  30, 0.01),
                                 0, 1e-4);
        double tracking_error_sum = 0.0;
        int tracking_error_count = 0;
        for (size_t index = 0; index < tracking_error.size(); ++index) {
            if (tracking_status[index] && std::isfinite(tracking_error[index])) {
                tracking_error_sum += tracking_error[index];
                ++tracking_error_count;
            }
        }
        const float mean_tracking_error = tracking_error_count > 0
                                              ? static_cast<float>(tracking_error_sum /
                                                                   tracking_error_count)
                                              : std::numeric_limits<float>::infinity();

        // A backward pass rejects LK matches that merely converged somewhere
        // plausible after a cut.  It is a local CPU check, not a future frame.
        std::vector<cv::Point2f> returned_points;
        std::vector<uchar> backward_status;
        std::vector<float> backward_error;
        cv::calcOpticalFlowPyrLK(current, motion->previous, destination_points,
                                 returned_points, backward_status, backward_error,
                                 cv::Size(21, 21), 3,
                                 cv::TermCriteria(cv::TermCriteria::COUNT |
                                                      cv::TermCriteria::EPS,
                                                  30, 0.01),
                                 0, 1e-4);
        std::vector<cv::Point2f> tracked_source;
        std::vector<cv::Point2f> tracked_destination;
        tracked_source.reserve(source_points.size());
        tracked_destination.reserve(source_points.size());
        for (size_t index = 0; index < source_points.size(); ++index) {
            const cv::Point2f &point = destination_points[index];
            if (tracking_status[index] && backward_status[index] &&
                cv::norm(returned_points[index] - source_points[index]) <= 1.5F &&
                std::isfinite(point.x) && std::isfinite(point.y) &&
                point.x >= 0.0F && point.y >= 0.0F && point.x < width && point.y < height) {
                tracked_source.push_back(source_points[index]);
                tracked_destination.push_back(point);
            }
        }
        result.track_count = static_cast<int>(tracked_source.size());

        if (tracked_source.size() < kMinimumTracks) {
            result.scene_cut = image_difference > kSceneDifferenceThreshold;
            motion->clear_trajectory();
            motion->set_reference(current, timestamp_seconds);
            return result;
        }

        cv::Mat inlier_mask;
        const cv::Mat affine = cv::estimateAffinePartial2D(
            tracked_source, tracked_destination, inlier_mask, cv::RANSAC, 2.0,
            2000, 0.99, 10);
        if (affine.empty() || inlier_mask.empty()) {
            result.scene_cut = image_difference > kSceneDifferenceThreshold;
            motion->clear_trajectory();
            motion->set_reference(current, timestamp_seconds);
            return result;
        }

        const double a00 = affine.at<double>(0, 0);
        const double a10 = affine.at<double>(1, 0);
        const float roll = static_cast<float>(std::atan2(a10, a00));
        const float cosine = std::cos(roll);
        const float sine = std::sin(roll);

        // Work about the same image center used by the geometry pass.  An
        // origin-based affine translation includes (I - R) * center for a
        // pure roll and would otherwise make stabilization drift sideways.
        const float center_x = static_cast<float>(width) * 0.5F;
        const float center_y = static_cast<float>(height) * 0.5F;
        std::vector<float> translations_x;
        std::vector<float> translations_y;
        int inlier_count = 0;
        const size_t mask_count = inlier_mask.total();
        const uchar *const mask = inlier_mask.ptr<uchar>();
        for (size_t index = 0; index < mask_count; ++index) {
            if (mask[index] == 0)
                continue;
            const cv::Point2f &source = tracked_source[index];
            const cv::Point2f &destination = tracked_destination[index];
            const float source_x = source.x - center_x;
            const float source_y = source.y - center_y;
            translations_x.push_back(destination.x - center_x -
                                     (cosine * source_x - sine * source_y));
            translations_y.push_back(destination.y - center_y -
                                     (sine * source_x + cosine * source_y));
            ++inlier_count;
        }

        result.inlier_count = inlier_count;
        result.inlier_ratio = tracked_source.empty()
                                  ? 0.0F
                                  : static_cast<float>(inlier_count) /
                                        static_cast<float>(tracked_source.size());
        if (inlier_count == 0) {
            result.scene_cut = image_difference > kSceneDifferenceThreshold;
            motion->clear_trajectory();
            motion->set_reference(current, timestamp_seconds);
            return result;
        }

        // estimateAffinePartial2D permits scale.  Use only its rotation and
        // recompute the translation from rigid residuals before stabilization.
        const float translation_x = median(std::move(translations_x));
        const float translation_y = median(std::move(translations_y));
        std::vector<float> reprojection_errors;
        reprojection_errors.reserve(static_cast<size_t>(inlier_count));
        for (size_t index = 0; index < mask_count; ++index) {
            if (mask[index] == 0)
                continue;
            const cv::Point2f &source = tracked_source[index];
            const cv::Point2f &destination = tracked_destination[index];
            const float source_x = source.x - center_x;
            const float source_y = source.y - center_y;
            const float predicted_x = center_x + cosine * source_x - sine * source_y +
                                      translation_x;
            const float predicted_y = center_y + sine * source_x + cosine * source_y +
                                      translation_y;
            reprojection_errors.push_back(std::hypot(destination.x - predicted_x,
                                                      destination.y - predicted_y));
        }
        result.median_reprojection_error = median(std::move(reprojection_errors));
        result.valid = result.track_count >= kMinimumTracks &&
                       result.inlier_ratio >= kMinimumInlierRatio &&
                       result.median_reprojection_error <= kMaximumMedianReprojectionError;

        // A large frame difference is a cut only when optical-flow confidence
        // also failed.  This keeps an ordinary textured pan or rotation from
        // spuriously resetting the stabilizer.
        result.scene_cut = image_difference > kSceneDifferenceThreshold &&
                           (!result.valid || result.inlier_ratio < 0.75F ||
                            mean_tracking_error > kMaximumConfidentTrackingError);
        if (result.scene_cut)
            result.valid = 0;
        if (!result.valid || result.scene_cut) {
            motion->clear_trajectory();
            motion->set_reference(current, timestamp_seconds);
            return result;
        }

        // Compose incremental centered transforms.  Adding translations would
        // be wrong once the camera has rolled: T_next = R_increment * T + t.
        const float prior_pose_x = motion->pose_x;
        const float prior_pose_y = motion->pose_y;
        motion->pose_x = cosine * prior_pose_x - sine * prior_pose_y + translation_x;
        motion->pose_y = sine * prior_pose_x + cosine * prior_pose_y + translation_y;
        motion->pose_roll = wrapped_angle(motion->pose_roll + roll);

        const float displacement = std::hypot(translation_x, translation_y);
        const float speed = displacement / static_cast<float>(dt);
        const float previous_length = std::hypot(motion->last_increment.x,
                                                 motion->last_increment.y);
        const float directional_agreement = previous_length > 0.001F && displacement > 0.001F
                                                ? (translation_x * motion->last_increment.x +
                                                   translation_y * motion->last_increment.y) /
                                                      (displacement * previous_length)
                                                : 0.0F;
        if (speed >= 1.5F && directional_agreement >= 0.7F)
            motion->pan_seconds += static_cast<float>(dt);
        else
            motion->pan_seconds = std::max(0.0F, motion->pan_seconds - static_cast<float>(dt));
        motion->last_increment = {translation_x, translation_y};

        // Fast follow only after a directionally consistent pan has persisted;
        // short alternating motion retains the requested smoothing horizon.
        float effective_smoothing = smoothing_seconds;
        if (motion->pan_seconds >= 0.12F)
            effective_smoothing = std::min(effective_smoothing, 0.015F);
        const float alpha = effective_smoothing <= 0.0F
                                ? 1.0F
                                : 1.0F - std::exp(-static_cast<float>(dt) / effective_smoothing);
        motion->smooth_x += alpha * (motion->pose_x - motion->smooth_x);
        motion->smooth_y += alpha * (motion->pose_y - motion->smooth_y);
        motion->smooth_roll = wrapped_angle(
            motion->smooth_roll + alpha * wrapped_angle(motion->pose_roll - motion->smooth_roll));

        // Convert the difference of smoothed and measured poses into the
        // transform from the current image back to the smoothed trajectory.
        const float correction_roll = wrapped_angle(motion->smooth_roll - motion->pose_roll);
        const float correction_cosine = std::cos(correction_roll);
        const float correction_sine = std::sin(correction_roll);
        const float correction_x = motion->smooth_x -
                                   (correction_cosine * motion->pose_x -
                                    correction_sine * motion->pose_y);
        const float correction_y = motion->smooth_y -
                                   (correction_sine * motion->pose_x +
                                    correction_cosine * motion->pose_y);
        result.translation_x = strength * correction_x / static_cast<float>(width);
        result.translation_y = strength * correction_y / static_cast<float>(height);
        result.roll_radians = strength * correction_roll;
        motion->set_reference(current, timestamp_seconds);
        return result;
    } catch (const cv::Exception &) {
        motion->clear_trajectory();
        return result;
    } catch (const std::exception &) {
        motion->clear_trajectory();
        return result;
    }
}
