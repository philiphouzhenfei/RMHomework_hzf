# Task_3

测试用图片放在 `imgs/` 文件夹下，测试视频放在 `videos/` 文件夹下，中途测试图片可放在 `test/` 文件夹下，输出图像命名应标明内容。

本次任务要求在工业相机中识别真实的装甲板。因为这次作业需要装甲板，建议先拿 `imgs/` 里面的图片做测试，然后用 `videos/` 里面的视频做测试，最后有空可以来实验室借真实装甲板做实体测试（在实验室里面用，不能带走！带走了你学长就没有装甲板测自瞄啦！），我们会提供可用的工业相机驱动程序。

最终会要求同学们将自己的算法抽象为一个函数，编译为动态库，交由我们的评测器进行性能测试。接口定义为：

```cpp
std::vector<std::vector<cv::Point2i>> Detect(const cv::Mat& bgr)
```

其中参数 `bgr` 为输入的 BGR 图像，返回值为一个二维数组，第一维表示检测到的装甲板数量，第二维表示每个装甲板的四个顶点坐标。坐标顺序为左上、左下、右下、右上，无检测时返回 `{}`。函数实现中无需绘图，同时需要保证能够同时识别红色与蓝色装甲板。

要求：
1. 用矩形框出装甲板或者框出两个灯条。
2. 装甲板与摄像头的距离与姿态不是固定不变的，要求识别率不会因距离远近与姿态变化降低太多。
3. 对于每个装甲板，画出其四角点连线与中心点。
4. 完成作业后请在**周日**之前前往实验室进行答辩与评测。

装甲板灯条示意如图：
![red_armor](imgs/red_straight_ahead.png)
![blue_armor](imgs/blue_straight_ahead.png)

## 建议目录结构

```bash
./
├── CMakeLists.txt
├── README.md
├── imgs/                           # 测试图片
│   ├── blue_straight_ahead.png		# 正对蓝色装甲板
│   ├── blue_tilted_left.png		# 左倾蓝色装甲板
│   ├── blue_tilted_right.png		# 右倾蓝色装甲板
│   ├── red_straight_ahead.png		# 正对红色装甲板
│   ├── red_tilted_left.png			# 左倾红色装甲板
│   └── red_tilted_right.png		# 右倾红色装甲板
├── videos/                         # 测试视频
│   └── armor.avi
├── test/                           # 中途测试图片（可选）
├── include/
├── src/
│   ├── armor_detector.cpp          # 带有绘图、调试信息与 main 的装甲板检测算法实现
│   └── armor_detector_impl.cpp     # 不带绘图与调试信息的装甲板检测算法实现，应当编译为动态库。          
└── build/
│   ├── armor_detector
│   └── libarmor_detector_impl.so    
```



## 注意事项

尽可能地**不借助** AI 完成本次作业。
