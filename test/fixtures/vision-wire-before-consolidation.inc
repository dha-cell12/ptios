// Frozen sender and receiver admission from ee721342, before wire consolidation.
static NSData *TLinkRunUIServiceVisionOCRPNG(NSData *pngData,
                                             CGRect region,
                                             NSString *customWords,
                                             CGFloat minimumTextHeight,
                                             int levelValue,
                                             NSString *languages,
                                             BOOL languageCorrection,
                                             NSString *profile)
{
    if (pngData.length == 0) return TLinkError(@"uiservice_ocr_bridge_empty_png");
    NSString *line = [NSString stringWithFormat:@"3;;%lu;;%.0f;;%.0f;;%.0f;;%.0f;;%.8f;;%d;;%@;;%@;;%d;;%@\n",
                      (unsigned long)pngData.length, region.origin.x, region.origin.y,
                      region.size.width, region.size.height, minimumTextHeight, levelValue,
                      TLinkBase64UTF8String(customWords), TLinkBase64UTF8String(languages),
                      languageCorrection ? 1 : 0, profile ?: @"app_cpu"];
    return TLinkSendUIServiceVisionOCRRequest(line, pngData, 3);
}

static NSData *TLinkRunUIServiceVisionOCRRawRGBA(NSData *rgbaData,
                                                 int width,
                                                 int height,
                                                 int bytesPerRow,
                                                 CGRect region,
                                                 NSString *customWords,
                                                 CGFloat minimumTextHeight,
                                                 int levelValue,
                                                 NSString *languages,
                                                 BOOL languageCorrection,
                                                 NSString *profile)
{
    if (rgbaData.length == 0 || width <= 0 || height <= 0 || bytesPerRow < width * 4 ||
        rgbaData.length != (NSUInteger)bytesPerRow * (NSUInteger)height) {
        return TLinkError(@"uiservice_ocr_bridge_invalid_raw_rgba");
    }
    NSString *line = [NSString stringWithFormat:
        @"4;;%lu;;%d;;%d;;%d;;%.0f;;%.0f;;%.0f;;%.0f;;%.8f;;%d;;%@;;%@;;%d;;%@\n",
        (unsigned long)rgbaData.length, width, height, bytesPerRow,
        region.origin.x, region.origin.y, region.size.width, region.size.height,
        minimumTextHeight, levelValue, TLinkBase64UTF8String(customWords),
        TLinkBase64UTF8String(languages), languageCorrection ? 1 : 0,
        profile ?: @"app_cpu"];
    return TLinkSendUIServiceVisionOCRRequest(line, rgbaData, 4);
}

static id Decode(NSString *line,NSData *inlineImageData){
    NSArray<NSString *> *parts = [[line ?: @"" stringByTrimmingCharactersInSet:
        NSCharacterSet.whitespaceAndNewlineCharacterSet] componentsSeparatedByString:@";;"];
    BOOL version2Request = parts.count >= 12 && [parts[0] isEqualToString:@"2"];
    BOOL version3Request = parts.count >= 12 && [parts[0] isEqualToString:@"3"];
    BOOL version4Request = parts.count >= 15 && [parts[0] isEqualToString:@"4"];
    if (!version2Request && !version3Request && !version4Request) {
        return @"-1;;uiservice_ocr_bad_request protocol=2_or_3_or_4_required\r\n";
    }

    NSData *imageData = inlineImageData;
    if (version2Request) {
        NSString *imagePath = parts[1];
        if (![imagePath hasPrefix:@"/var/mobile/Library/TLinkauto/tmp/appocr-"]) {
            return @"-1;;uiservice_ocr_path_rejected\r\n";
        }
        imageData = [NSData dataWithContentsOfFile:imagePath];
        if (imageData.length == 0 || imageData.length > (32 * 1024 * 1024)) {
            return [NSString stringWithFormat:@"-1;;uiservice_ocr_png_missing_or_too_large path=%@\r\n", imagePath];
        }
    } else {
        unsigned long long declaredLength = [parts[1] longLongValue];
        if (declaredLength == 0 || declaredLength > (32ULL * 1024ULL * 1024ULL) ||
            imageData.length != (NSUInteger)declaredLength) {
            return [NSString stringWithFormat:
                @"-1;;uiservice_ocr_inline_length_mismatch declared=%llu actual=%lu\r\n",
                declaredLength, (unsigned long)imageData.length];
        }
    }
    return @{@"parts":parts,@"imageData":imageData,@"raw":@(version4Request),@"metadataOffset":@(version4Request?5:2)};
}
