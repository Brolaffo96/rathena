// node --test tools/projectnt/test_raffina.mjs
// Riproduce il dialogo NPC senza client. Adatta la sintassi dello script a JS
// e fornisce i comandi dell'interprete per un inventario di due Knife +0.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import { runInNewContext } from 'node:vm';

const npc = readFileSync(new URL('../../npc/custom/projectnt/raffina.txt', import.meta.url), 'utf8');
const dialogo = npc.split(/function\s+script\s+F_PNT_MultiRefiner\s*\{/)[1].split(/^}/m)[0]
    .replaceAll('.@', 'v.')
    .replace(/\bmes (.*);/g, 'mes($1);')
    .replace(/\b(next|close|end|clear);/g, '$1();');
const script = '(function(){' + dialogo.replaceAll('close();', 'return;') + '})()';

// 0 = garantito, 1 = rischio ordinario, 2 = anche carte a rischio.
for (const [modo, rischio, accetta = true] of [[1, 0], [2, 0], [3, 0], [1, 1], [2, 1], [1, 2], [2, 2], [2, 2, false]]) {
    const caso = ['Single', 'All', 'Cancel'][modo - 1] + [' garantito', ' con rischio', ' con carte'][rischio];
    test('costi e ricevuta per ' + caso + (accetta ? '' : ' e rifiuto'), () => {
        let pagina = [], speso = false, scelte = 0;
        const mes = testo => pagina.push(testo);
        runInNewContext(script, {
            v: { inizio: 0 }, min: Math.min, mes,
            clear() { pagina = []; },
            next() {
                assert.ok(!speso, 'il dialogo potrebbe scadere prima della ricevuta');
                pagina = [];
            },
            pnt_raffina_apri: () => 1,
            pnt_raffina_voce: () => '+0 Knife [3] x2',
            pnt_raffina_livelli: () => '+1:+2:+3:+4:+5:+6:+7:+8:+9:+10',
            pnt_raffina_preventivo(riga, livello, tutte) {
                assert.equal(riga, 0);
                assert.equal(livello, rischio ? 8 : 7);
                mes(tutte ? '14 x Phracon' : '7 x Phracon');
                mes(tutte ? 'Maximum cost: 700 Zeny' : 'Maximum cost: 350 Zeny');
                return tutte ? 2 : 1;
            },
            pnt_raffina_rischio(tutte) {
                assert.equal(Boolean(tutte), modo === 2);
                return rischio;
            },
            select(menu) {
                scelte++;
                if (scelte === 1) return 1;
                if (scelte === 2) return rischio ? 8 : 7;
                if (rischio && scelte === 4) {
                    assert.equal(menu, 'Cancel:Refine ' + modo + ' item(s)' +
                        (rischio === 2 ? ' - I accept card loss on failure' : ''));
                    assert.ok(!speso);
                    return accetta ? 2 : 1;
                }
                assert.equal(scelte, 3, 'nessuna conferma extra per i livelli sicuri');
                assert.match(menu, /Single:All/);
                assert.ok(!speso);
                for (const costo of ['7 x Phracon', '350 Zeny', '14 x Phracon', '700 Zeny'])
                    assert.ok(pagina.some(riga => riga.includes(costo)), 'costo non visibile: ' + costo);
                return modo;
            },
            pnt_raffina_conferma(tutte, consenso) {
                assert.equal(Boolean(tutte), modo === 2);
                assert.equal(Boolean(consenso), rischio === 2);
                speso = true;
                return 'Upgrade success!';
            },
        }, { timeout: 1000 });
        assert.equal(scelte, rischio ? 4 : 3);
        assert.equal(speso, modo !== 3 && accetta);
        if (speso)
            assert.deepEqual(pagina, ['[Auto Refiner]', 'Upgrade success!']);
    });
}

test('inventario vuoto suggerisce Equipment Switch e affitti', () => {
    const pagina = [];
    runInNewContext(script, {
        v: {},
        pnt_raffina_apri: () => 0,
        mes: testo => pagina.push(testo),
        select: () => assert.fail('nessun menu con inventario vuoto'),
    }, { timeout: 1000 });
    assert.deepEqual(pagina, [
        '[Auto Refiner]',
        'No eligible equipment.',
        'Unequip the item and remove it from Equipment Switch.',
        'Rentals cannot be refined.',
    ]);
});
