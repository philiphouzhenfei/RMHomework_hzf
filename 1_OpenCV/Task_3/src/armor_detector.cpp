#include <opencv2/imgcodecs.hpp>
#include <opencv2/highgui.hpp>
#include <opencv2/imgproc.hpp>
#include <iostream>
#include <vector>
#include <sys/time.h>
std::vector<std::vector<cv::Point2i>> Detect(const cv::Mat& bgr);

int main()
{
    
    std::string path = "../imgs/blue_straight_ahead.png";
    cv::Mat img = cv::imread(path);
    if (img.empty()) return -1;
    
    auto armors = Detect(img);

    cv::Mat vis = img.clone();
    for (const auto& pts : armors)
    {
        for (int i = 0; i < 4; ++i)
        {
            cv::line(vis, pts[i], pts[(i + 1) % 4], cv::Scalar(0, 255, 0), 2);
        }
    }

    cv::imshow("result", vis);
    cv::waitKey(0);
    return 0;
}