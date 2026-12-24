                CFIndex hlen = CFDataGetLength(f->data);
                if (hlen <= 0) {
                    releaseFrameCtx(f);
                    running = false;
                    endReason = @"empty_encoded_frame";
                    break;
                }

                uint64_t pts = (uint64_t)(streamSeconds * 90000.0);
                bool ok = true;
                writer.begin(); // One progress/absolute deadline across this complete access unit.

                if (profile->rawAnnexB) {
                    ok = writeRawAnnexBFrame(writer,
                                             (const uint8_t *)CFDataGetBytePtr(f->data),
                                             (size_t)hlen,
                                             f->key,
                                             (uint32_t)(frame & 0xFFFFFFFF),
                                             captureStartUs,
                                             captureDoneUs,
                                             f->encodeDoneUs);
                } else {
                    // Resend PAT/PMT on keyframes.
                    if (f->key) {
                        ok = sendTables(writer, &patCC, &pmtCC);
                    }

                    uint8_t pes[14] = {
                        0x00, 0x00, 0x01, 0xE0,
                        0x00, 0x00,
                        0x80,
                        0x80,
                        0x05,
                        (uint8_t)(0x21 | ((pts >> 29) & 0x0E)),
                        (uint8_t)(pts >> 22),
                        (uint8_t)(0x01 | ((pts >> 14) & 0xFE)),
                        (uint8_t)(pts >> 7),
                        (uint8_t)(0x01 | ((pts << 1) & 0xFE))
                    };

                    bool addPCR = ((frame % kPCRIntervalFrames) == 0);
                    if (ok) ok = writeTSPackets(writer,
                                        kTSVideoPid,
                                        pes,
                                        sizeof(pes),
                                        true,
                                        addPCR,
                                        pts,
                                        &vidCC);
                    if (ok) {
                        ok = writeTSPackets(writer,
                                            kTSVideoPid,
                                            (const uint8_t *)CFDataGetBytePtr(f->data),
                                            (size_t)hlen,
                                            false,
                                            false,
                                            pts,
                                            &vidCC);
                    }
                }

                releaseFrameCtx(f);

                if (!ok) {
                    running = false;
                    endReason = @"socket_send_failed";
                    break;
                }

