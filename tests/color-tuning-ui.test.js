'use strict';
const assert = require('assert'), fs = require('fs'), vm = require('vm');

function run(serviceSupports, initial) {
    const elements = {};
    ['colorMode', 'sceneCuts', 'colorTuningStatus'].forEach(id => elements[id] = {
        textContent: '', disabled: false, attributes: {},
        setAttribute(k, v) { this.attributes[k] = v; }, getAttribute(k) { return this.attributes[k]; }
    });
    let settings = Object.assign({ mean: 'encoded', darkIgnore: 0, saturation: 100, smoothing: 0, cut: 0 }, initial);
    const requests = [];
    function reply(uri, data) {
        requests.push({ uri, data: JSON.parse(JSON.stringify(data)) });
        if (!serviceSupports) return { returnValue: false, errorText: 'Unknown method "colorTuning"' };
        Object.assign(settings, data);
        return { returnValue: true, settings: Object.assign({}, settings), active: true };
    }
    const context = {
        document: { getElementById: id => elements[id] },
        callUri(uri, done, data) { done(reply(uri, data || {})); },
        call(method, done, data) { done(reply('luna://org.webosbrew.histogramhyperion.service/' + method, data || {})); }
    };
    vm.runInNewContext(fs.readFileSync('app/color-tuning.js', 'utf8'), context);
    return { elements, requests, settings: () => settings };
}

/* An older service without the method disables both controls. */
let ui = run(false);
assert(ui.elements.colorMode.disabled && ui.elements.sceneCuts.disabled);
assert.equal(ui.elements.colorMode.textContent, 'Color mode: Unavailable');
ui.elements.colorMode.onclick.call(ui.elements.colorMode);
assert.equal(ui.requests.length, 1);

/* Presets cycle Original -> Natural -> Bright -> Vivid -> Original. */
ui = run(true);
const mode = ui.elements.colorMode, cuts = ui.elements.sceneCuts;
assert(!mode.disabled && mode.textContent === 'Color mode: Original');
const expected = [['Natural', 'encoded', 25, 115], ['Bright', 'linear', 50, 120],
                  ['Vivid', 'highlight', 50, 130], ['Original', 'encoded', 0, 100]];
for (const [name, mean, dark, sat] of expected) {
    mode.onclick.call(mode);
    const sent = ui.requests[ui.requests.length - 1].data;
    assert.deepStrictEqual(sent, { mean, darkIgnore: dark, saturation: sat });
    assert.equal(mode.textContent, 'Color mode: ' + name);
    assert(ui.elements.colorTuningStatus.textContent.startsWith(name + ':'));
}

/* Values set through the API show as Custom; the next press returns to Original. */
Object.assign(ui.settings(), { saturation: 140 });
mode.onclick.call(mode);
assert.equal(mode.textContent, 'Color mode: Natural');
ui.settings().saturation = 140;
cuts.onclick.call(cuts);
assert.equal(mode.textContent, 'Color mode: Custom');
assert(ui.elements.colorTuningStatus.textContent.includes('saturation 140 %'));
mode.onclick.call(mode);
assert.equal(mode.textContent, 'Color mode: Original');

/* Saved custom values come after Vivid and are kept while cycling. */
Object.assign(ui.settings(), { customMean: 'highlight', customDarkIgnore: 40, customSaturation: 125 });
for (const name of ['Natural', 'Bright', 'Vivid']) {
    mode.onclick.call(mode);
    assert.equal(mode.textContent, 'Color mode: ' + name);
}
assert(ui.elements.colorTuningStatus.textContent.includes('Custom keeps highlight average, dark ignore 40 %, saturation 125 %'));
mode.onclick.call(mode);
assert.equal(mode.textContent, 'Color mode: Custom');
assert.deepStrictEqual(ui.requests[ui.requests.length - 1].data, { mean: 'highlight', darkIgnore: 40, saturation: 125 });
mode.onclick.call(mode);
assert.equal(mode.textContent, 'Color mode: Original');

/* Scene-cut smoothing toggles both values together. */
assert.equal(cuts.getAttribute('aria-checked'), 'true');
assert.deepStrictEqual(ui.requests.filter(r => 'smoothing' in r.data)[0].data, { smoothing: 150, cut: 20 });
cuts.onclick.call(cuts);
assert.equal(cuts.getAttribute('aria-checked'), 'false');
assert.equal(cuts.textContent, 'Smoothing with instant scene cuts: Off');
assert.deepStrictEqual(ui.requests[ui.requests.length - 1].data, { smoothing: 0, cut: 0 });

/* Smoothing set elsewhere without a cut threshold shows as off; the switch turns both on. */
ui = run(true, { smoothing: 300, cut: 0 });
assert.equal(ui.elements.sceneCuts.getAttribute('aria-checked'), 'false');
ui.elements.sceneCuts.onclick.call(ui.elements.sceneCuts);
assert.deepStrictEqual(ui.requests[ui.requests.length - 1].data, { smoothing: 150, cut: 20 });
console.log('PASS: color mode presets, custom values, scene-cut smoothing, older service');
