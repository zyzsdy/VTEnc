#include "gpu_filter.hpp"
#include "encoder_session.hpp"

#include <iostream>

using namespace vtenc;

int main() try {
    CVPixelBufferRef raw_pixel = nullptr;
    check_status(CVPixelBufferCreate(nullptr, 1280, 720, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                                     nullptr, &raw_pixel), "Create resize fixture");
    CFRef pixel(raw_pixel);
    CMVideoFormatDescriptionRef raw_format = nullptr;
    check_status(CMVideoFormatDescriptionCreateForImageBuffer(nullptr, pixel.get(), &raw_format), "Describe resize fixture");
    CFRef format(raw_format);

    const auto plan = [&](std::string_view size, std::string_view crop) {
        const std::array<std::string_view, 8> args{"-i", "input.ts", "-o", "output.mp4", "--output-res", size, "--crop", crop};
        auto config = parse_command_line(std::span(args).first(crop.empty() ? 6 : 8)).encode;
        if (!needs_gpu_filter(config, pixel.get())) throw std::runtime_error("Resize did not enable the GPU filter");
        config.filter.input_chroma = ChromaLocation::left;
        return make_filter_plan(config, format.get(), pixel.get());
    };
    const auto check = [&](std::string_view size, int width, int height, std::string_view crop = {}) {
        const auto result = plan(size, crop);
        if (result.width != width || result.height != height) {
            throw std::runtime_error("Unexpected size for " + std::string(size) + ": " +
                                     std::to_string(result.width) + "x" + std::to_string(result.height));
        }
    };
    check("0x0", 1280, 720);
    check("0:360", 1280, 360);
    check("480x0", 480, 640, "0,40,0,40");
    check("-1x-2", 960, 720, "160,0,160,0");
    check("-32:-32", 1280, 720);
    check("0:-32", 1280, 736);
    check("480x-1", 480, 270);
    check("-1:360", 640, 360);
    check("472x-1", 472, 266); // 265.5 rounds up.
    check("480x-2", 480, 270);
    check("-2:270", 480, 270);
    check("-2x270", 360, 270, "160,0,160,0");
    check("480x-2", 480, 240, "0,40,0,40");
    check("482x-2", 482, 272); // 271.125 rounds up.
    check("484x-2", 484, 272); // 272.25 rounds down.
    check("496x-2", 496, 280); // 279 is equidistant.
    check("480x-3", 480, 270);
    check("480:-16", 480, 272);
    check("-64x270", 512, 270);
    check("480x300", 480, 300);

    const auto reject = [&](std::string_view size, std::string_view diagnostic, std::string_view crop = {}) {
        try { (void)plan(size, crop); }
        catch (const std::runtime_error& error) {
            if (std::string_view(error.what()).find(diagnostic) != std::string_view::npos) return;
            throw;
        }
        throw std::runtime_error("Accepted invalid size for " + std::string(size));
    };
    reject("482x-1", "482x271");
    reject("-7:0", "Use -2");
    reject("-2x2147483646", "invalid size");
    reject("480x-2147483647", "invalid size");
    reject("2x-2", "invalid size", "0,160,0,160");
    std::cout << "PASS output size inference and bounds\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
