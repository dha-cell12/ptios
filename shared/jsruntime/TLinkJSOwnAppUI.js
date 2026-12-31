// Native support for consenting, in-process app integrations only.
// A fresh JSContext evaluates this fixed factory before any application JS.
(function (invoke, select) {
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
        if (id) return invoke(op,id,0,0);
        if (args.length !== 1 || typeof select !== 'function') return invalid();
        var input=args[0];
        if (!input || typeof input !== 'object') return invalid();
        try {
            var proto=Object.getPrototypeOf(input);
            if (proto!==Object.prototype&&proto!==null) return invalid();
            var keys=Reflect.ownKeys(input),out=Object.create(null);
            if (!keys.length||keys.length>8) return invalid();
            for(var i=0;i<keys.length;i++){
                var k=keys[i],d=Object.getOwnPropertyDescriptor(input,k);
                if(typeof k!=='string'||!d||!d.enumerable||!Object.prototype.hasOwnProperty.call(d,'value'))return invalid();
                var v=d.value;
                switch(k){
                    case 'role':if(!role(v))return invalid();break;
                    case 'text':case 'identifier':if(typeof v!=='string'||!v.length||v.length>512)return invalid();break;
                    case 'match':if(v!=='contains'&&v!=='exact'&&v!=='prefix')return invalid();break;
                    case 'caseSensitive':case 'visibleOnly':case 'clickableOnly':if(typeof v!=='boolean')return invalid();break;
                    case 'index':if(typeof v!=='number'||v<0||v>=128||Math.floor(v)!==v)return invalid();break;
                    default:return invalid();
                }
                out[k]=v;
            }
            if(!out.role&&!out.text&&!out.identifier)return invalid();
            return select(op,JSON.stringify(out));
        } catch (_) { return invalid(); }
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
