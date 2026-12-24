static bool sendTables(TLinkH264Socket &writer, uint8_t *patCC, uint8_t *pmtCC) {
    NSData *pat = buildPAT((*patCC)++);
    NSData *pmt = buildPMT((*pmtCC)++);
    uint8_t tables[376];
    memcpy(tables, pat.bytes, 188); memcpy(tables + 188, pmt.bytes, 188);
    return sendAll(writer, tables, sizeof(tables));
}

