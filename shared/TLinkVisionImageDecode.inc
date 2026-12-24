    if (imageData.length == 0) {
        if (error) *error = @"empty_image_data";
        return nil;
    }

    CGImageSourceRef source = CGImageSourceCreateWithData((__bridge CFDataRef)imageData, NULL);
    if (!source) {
        if (error) *error = @"image_source_create_failed";
        return nil;
    }
    CGImageRef decoded = CGImageSourceCreateImageAtIndex(source, 0, NULL);
    CFRelease(source);
    if (!decoded) {
        if (error) *error = @"image_decode_failed";
        return nil;
    }

    size_t width = CGImageGetWidth(decoded);
    size_t height = CGImageGetHeight(decoded);
    if (width == 0 || height == 0 || width > 12000 || height > 12000) {
        CGImageRelease(decoded);
        if (error) *error = @"image_bad_dimensions";
        return nil;
    }

    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    size_t bytesPerRow = width * 4;
    CGContextRef context = CGBitmapContextCreate(NULL,
                                                 width,
                                                 height,
                                                 8,
                                                 bytesPerRow,
                                                 colorSpace,
                                                 kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst);
    CGColorSpaceRelease(colorSpace);
    if (!context) {
        CGImageRelease(decoded);
        if (error) *error = @"compact_bgra_context_create_failed";
        return nil;
    }

    CGContextSetBlendMode(context, kCGBlendModeCopy);
    CGContextDrawImage(context, CGRectMake(0, 0, (CGFloat)width, (CGFloat)height), decoded);
    CGImageRef rgbImage = CGBitmapContextCreateImage(context);
    CGContextRelease(context);
    CGImageRelease(decoded);
    if (!rgbImage && error) *error = @"rgb_image_create_failed";
    return rgbImage;
