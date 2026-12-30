// Native support for consenting, in-process app integrations only.
// A fresh JSContext evaluates this fixed factory before any application JS.
(function (invoke) {
    'use strict';
    function invalid() { return {ok:false,code:'invalid_argument',retryable:false}; }
    function role(value) {
        switch (value) {
            case 'element': return 1; case 'button': return 2; case 'link': return 3; case 'image': return 4;
            case 'heading': return 5; case 'adjustable': return 6; case 'search_field': return 7; case 'text': return 8;
            default: return 0;
        }
    }
    function byRole(op, args) {
        var id = args.length === 1 ? role(args[0]) : 0;
        return id ? invoke(op,id,0,0) : invalid();
    }
    return Object.freeze({
        ui: Object.freeze({
            snapshot: function () { return arguments.length ? invalid() : invoke(1,0,0,0); },
            find: function (r) { return byRole(2,arguments); },
            at: function (x,y) {
                if (arguments.length !== 2 || typeof x !== 'number' || typeof y !== 'number' ||
                    !(x >= 0 && x < 16384 && y >= 0 && y < 16384)) return invalid();
                return invoke(3,0,x,y);
            }
        }),
        // Single samples; deliberately not blocking wait.element/elementGone.
        observe: Object.freeze({
            element: function (r) { return byRole(4,arguments); },
            elementGone: function (r) { return byRole(5,arguments); }
        })
    });
})
