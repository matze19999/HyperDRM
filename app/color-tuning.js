'use strict';
/* Color mode and scene-cut smoothing for histogram capture (colorTuning). */
(function() {
    var modeButton = document.getElementById('colorMode');
    var cutsButton = document.getElementById('sceneCuts');
    var status = document.getElementById('colorTuningStatus');
    if (!modeButton || !cutsButton || !status) return;
    var presets = [
        { name: 'Original', mean: 'encoded', darkIgnore: 0, saturation: 100,
          text: 'Original: the plain average of each region, as in earlier versions.' },
        { name: 'Natural', mean: 'encoded', darkIgnore: 25, saturation: 115,
          text: 'Natural: closest to PicCap in brightness and saturation, with the same accuracy as Original.' },
        { name: 'Bright', mean: 'linear', darkIgnore: 50, saturation: 120,
          text: 'Bright: mixes colors as light does; dark parts of a region dim it less.' },
        { name: 'Vivid', mean: 'highlight', darkIgnore: 50, saturation: 130,
          text: 'Vivid: bright highlights and strong colors. Further from the picture than Natural.' }
    ];
    var SMOOTHING = 150, CUT = 20;
    var settings = null, busy = false;

    function presetIndex(s) {
        for (var i = 0; i < presets.length; i++) {
            var p = presets[i];
            if (s.mean === p.mean && s.darkIgnore === p.darkIgnore && s.saturation === p.saturation) return i;
        }
        return -1;
    }

    function show() {
        var available = settings !== null;
        modeButton.disabled = cutsButton.disabled = busy || !available;
        if (!available) {
            modeButton.textContent = 'Color mode: Unavailable';
            status.textContent = 'This service version does not support color modes.';
            return;
        }
        var index = presetIndex(settings);
        modeButton.textContent = 'Color mode: ' + (index >= 0 ? presets[index].name : 'Custom');
        var saved = !settings.customMean ? '' : ' Custom keeps ' + settings.customMean + ' average, dark ignore ' +
            settings.customDarkIgnore + ' %, saturation ' + settings.customSaturation + ' %.';
        var cuts = settings.smoothing > 0 && settings.cut > 0;
        cutsButton.setAttribute('aria-checked', String(cuts));
        cutsButton.textContent = 'Smoothing with instant scene cuts: ' + (cuts ? 'On' : 'Off');
        status.textContent = index >= 0 ? presets[index].text + saved :
            'Custom: ' + settings.mean + ' average, dark ignore ' + settings.darkIgnore +
            ' %, saturation ' + settings.saturation + ' % (set in Home Assistant or the service API). ' +
            'Kept when you switch to another mode.';
    }

    function apply(result) {
        busy = false;
        if (result && result.returnValue !== false && result.settings) settings = result.settings;
        show();
    }

    function change(values) {
        if (busy || settings === null) return;
        busy = true;
        show();
        call('colorTuning', apply, values);
    }

    modeButton.onclick = function() {
        if (this.disabled) return;
        /* Original, Natural, Bright, Vivid, then the saved Custom values if any. */
        var index = presetIndex(settings);
        if (index === presets.length - 1 && settings.customMean) {
            change({ mean: settings.customMean, darkIgnore: settings.customDarkIgnore,
                     saturation: settings.customSaturation });
            return;
        }
        var next = presets[index < 0 ? 0 : (index + 1) % presets.length];
        change({ mean: next.mean, darkIgnore: next.darkIgnore, saturation: next.saturation });
    };
    cutsButton.onclick = function() {
        if (this.disabled) return;
        var on = settings.smoothing > 0 && settings.cut > 0;
        change(on ? { smoothing: 0, cut: 0 } : { smoothing: SMOOTHING, cut: CUT });
    };
    /* Read without the action error banner: older services lack the method. */
    callUri('luna://org.webosbrew.histogramhyperion.service/colorTuning', function(result) {
        settings = result && result.returnValue !== false && result.settings ? result.settings : null;
        show();
    }, {});
    show();
})();
