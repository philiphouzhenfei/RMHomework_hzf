// include/armor_detector.hpp
#pragma once
#include <opencv2/core.hpp>
#include <vector>

std::vector<std::vector<cv::Point2i>> Detect(const cv::Mat& bgr);
