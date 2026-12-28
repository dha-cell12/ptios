# Retired JavaScript v1 regression inputs

These 42 JS files and their historical bundle metadata are test data only.
They were removed from the Root package layout, TrollStore app tree and the
active TestHost script directory. Production examples are exclusively under
`Examples-JavaScript-v2/`; the six current lab observations are under
`Qualification-JavaScript-v2/`.

`inventory.json` pins the 82 original Git blobs and previous paths from commit
08b913e6. Existing native/protocol regression tests read these inputs directly;
they are not shipped, auto-imported, installed or run on a device. The package
validator rejects JavaScript in the retired Root examples location and any
TrollStore CompatibilityExamples resource. Existing user files on a device are
not touched. Independent RAW recordings and native/controller protocols remain
outside JavaScript example retirement.
