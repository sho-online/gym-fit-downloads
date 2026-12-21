/* جولة جوّه ويندوز الحقيقي: نتصل بالـWebView2 عن طريق منفذ التحكّم */
const puppeteer = require('puppeteer-core');
const fs = require('fs');
const SERIAL = process.env.GYM_TEST_SERIAL || '';
const PHONE = '01000000000';
const sleep = ms => new Promise(r => setTimeout(r, ms));
const ROUTES = ['dash','members','pos','invoices','trainers','reports','cash','shifts','debts','attendance','audit','settings'];
const MEM = 500, INV = 5000, EACH = 2000000;

(async () => {
  const out = { started: new Date().toISOString() };
  const b = await puppeteer.connect({ browserURL: 'http://127.0.0.1:9222', defaultViewport: null });
  const pages = await b.pages();
  const p = pages.find(x => x.url().indexOf('gym-fit') >= 0) || pages[0];
  out.page = p.url();
  await p.bringToFront();
  await p.waitForSelector('#gtDev, #lgPin, #app', { timeout: 90000 });

  const gate = await p.evaluate(() => { const g = document.getElementById('gate'); return !!(g && !g.classList.contains('hidden')); });
  out.gateVisible = gate;
  if (gate) {
    out.deviceCode = await p.$eval('#gtDev', e => e.value);
    await p.type('#gtPhone', PHONE);
    await p.type('#gtCode', SERIAL);
    await p.click('#gtGo');
    await p.waitForFunction(() => { const l = document.getElementById('login'); return l && !l.classList.contains('hidden'); }, { timeout: 90000 });
    out.activated = true;
  }
  const needLogin = await p.evaluate(() => { const l = document.getElementById('login'); return l && !l.classList.contains('hidden'); });
  if (needLogin) { await p.type('#lgPin', '1234'); await p.click('#lgGo'); await sleep(1500); }
  out.loggedIn = await p.evaluate(() => { const a = document.getElementById('app'); return !!(a && !a.classList.contains('hidden')); });
  await p.screenshot({ path: 'shot-win-00-home.png' });

  // بيانات تقيلة: ١٠ مليار جنيه
  out.seed = await p.evaluate(async (mem, inv, each) => {
    const t = Date.now(); const s = DB.state; const pk = s.packages[0]; const now = Date.now();
    s.members = []; s.invoices = []; s.payments = []; s.cashMoves = []; s.debts = []; s.subscriptions = []; s.attendance = []; s.audit = [];
    for (let i = 0; i < mem; i++) s.members.push({ id: 'm_' + i, code: 'GYM-' + String(i + 1).padStart(4, '0'), name: 'عضو اختبار ' + i, phone: '0100' + (1000000 + i), photo: '', birth: '', joinedAt: now - i * 86400000, trainerId: '', status: 'active', notes: '', createdAt: now, createdBy: 'u_owner' });
    let sum = 0;
    for (let i = 0; i < inv; i++) {
      const m = s.members[i % mem]; const amount = each * 100;
      s.invoices.push({ id: 'i_' + i, no: 'INV-' + String(i + 1).padStart(6, '0'), type: 'sale', kind: 'sale', memberId: m.id, memberName: m.name,
        items: [{ kind: 'package', id: pk.id, name: pk.name, qty: 1, price: amount, cost: 0, total: amount }], subtotal: amount, discount: 0, tax: 0, taxRate: 0,
        total: amount, paid: amount, due: 0, payments: [{ method: 'cash', amount: amount }], method: 'cash', cashierId: 'u_owner', cashierName: 'شو جيم فيت',
        shiftId: null, at: now - i * 60000, status: 'paid', note: '', subscriptionId: null, trainerId: null });
      s.payments.push({ id: 'p_' + i, invoiceId: 'i_' + i, memberId: m.id, amount: amount, method: 'cash', kind: 'sale', at: now - i * 60000, cashierId: 'u_owner', shiftId: null, note: 'INV-' + (i + 1) });
      s.cashMoves.push({ id: 'cm_' + i, dir: 'in', amount: amount, kind: 'sale', refId: 'i_' + i, at: now - i * 60000, shiftId: null, note: 'فاتورة INV-' + (i + 1), boxId: 'cb_main' });
      sum += amount;
    }
    s.counters = s.counters || {}; s.counters.member = mem; s.counters.invoice = inv;
    const t2 = Date.now(); await DB.save(true);
    return { buildMs: t2 - t, saveMs: Date.now() - t2, expectedTotal: sum, bytes: JSON.stringify(s).length };
  }, MEM, INV, EACH);

  const t0 = Date.now();
  await p.reload({ waitUntil: 'domcontentloaded' });
  await p.waitForFunction('window.DB && DB.ready === true', { timeout: 180000 });
  out.reloadReadyMs = Date.now() - t0;
  await p.evaluate(() => { const l = document.getElementById('login'); if (l && !l.classList.contains('hidden')) { document.getElementById('lgPin').value = '1234'; document.getElementById('lgGo').click(); } });
  await sleep(1200);
  await p.evaluate(() => { DB.state.session = { userId: 'u_owner', at: Date.now() }; DB.save(true); });
  await p.evaluate(() => { if (!C.myShift()) C.openShift(0); });

  out.screens = {};
  for (const r of ROUTES) {
    const ms = await p.evaluate(x => { const t = performance.now(); location.hash = '#/' + x; UI.render(); return Math.round(performance.now() - t); }, r);
    await sleep(500);
    const info = await p.evaluate(() => ({
      txt: (document.querySelector('.main') || {}).textContent.length,
      inputs: document.querySelectorAll('.main input,.main select').length,
      buttons: document.querySelectorAll('.main button').length,
      rows: document.querySelectorAll('.main table tbody tr').length,
      overflow: document.documentElement.scrollWidth - innerWidth
    }));
    out.screens[r] = Object.assign({ renderMs: ms }, info);
    await p.screenshot({ path: 'shot-win-' + r + '.png' });
  }

  // فاتورة جديدة من نقطة البيع + قياس
  out.sale = await p.evaluate(async () => {
    location.hash = '#/pos'; UI.render(); await new Promise(r => setTimeout(r, 600));
    const before = { inv: DB.state.invoices.length, box: C.boxBalance('cb_main') };
    const pick = document.querySelector('[data-pick]'); if (pick) pick.click();
    await new Promise(r => setTimeout(r, 400));
    const svc = document.querySelector('[data-svc]'); if (svc) svc.click();
    await new Promise(r => setTimeout(r, 400));
    const btn = document.getElementById('posSave'); if (!btn) return { err: 'no save btn' };
    const t = performance.now(); btn.click();
    let w = 0; while (DB.state.invoices.length === before.inv && w < 5000) { await new Promise(r => setTimeout(r, 25)); w += 25; }
    const clickToSaved = Math.round(performance.now() - t);
    await new Promise(r => setTimeout(r, 400));
    const last = DB.state.invoices[DB.state.invoices.length - 1];
    return { before, after: { inv: DB.state.invoices.length, box: C.boxBalance('cb_main') }, clickToSaved, total: last && last.total, no: last && last.no };
  });
  await p.screenshot({ path: 'shot-win-pos-sale.png' });

  out.checks = await p.evaluate(() => {
    const s = DB.state;
    const allSum = s.invoices.reduce((a, b) => a + b.total, 0);
    const inSum = s.cashMoves.filter(m => m.dir === 'in').reduce((a, b) => a + b.amount, 0);
    const outSum = s.cashMoves.filter(m => m.dir === 'out').reduce((a, b) => a + b.amount, 0);
    return { allSum, boxMain: C.boxBalance('cb_main'), movesIn: inSum, movesOut: outSum, boxCheck: C.boxBalance('cb_main') === (inSum - outSum) };
  });

  // صورة الشاشة كاملة (عشان شريط العنوان الويندوز يبان)
  out.ok = true;
  fs.writeFileSync('walk-win.json', JSON.stringify(out, null, 1));
  console.log(JSON.stringify(out, null, 1));
  await b.disconnect();
})().catch(e => { console.error('WALK ERR', e.message); process.exit(1); });
