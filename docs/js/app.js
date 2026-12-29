/* XTEINK-Tag web configurator — all local, no uploads. */
(function () {
  'use strict';
  var C = window.XteinkTagCore;
  var DEVICES = {
    x3: { name: 'X3', w: 528, h: 792, shake: true, rtc: true, note: '3.7" · 搖晃換圖 · RTC 日期照片 · 電量計' },
    x4: { name: 'X4', w: 480, h: 800, shake: false, rtc: false, note: '4.3" · USB-C · 無搖晃/日期照片' }
  };
  var device = 'x3';
  var W = DEVICES.x3.w, H = DEVICES.x3.h;
  var $ = function (id) { return document.getElementById(id); };

  var state = {
    photos: [],        // {name, img(ImageBitmap/HTMLImageElement), frame(Uint8Array), kind:'photo'|'card'}
    selected: -1,
    schedule: [],      // {date, label, photoIndex}
    keypairs: [],
    firmware: null,    // Uint8Array
    firmwareName: '',
    bleDevice: null,
    bleChar: null
  };

  function download(name, data, type) {
    var blob = new Blob([data], { type: type || 'application/octet-stream' });
    var a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = name;
    a.click();
    setTimeout(function () { URL.revokeObjectURL(a.href); }, 4000);
  }

  /* ---------- photo pipeline ---------- */
  var work = document.createElement('canvas');
  function renderPhotoFrame(photo) {
    work.width = W; work.height = H;
    var ctx = work.getContext('2d', { willReadFrequently: true });
    ctx.fillStyle = '#fff'; ctx.fillRect(0, 0, W, H);
    if (photo.kind === 'card') {
      ctx.drawImage(photo.canvas, 0, 0);
    } else {
      var img = photo.img;
      var zoom = $('zoom').value / 100;
      var scale = Math.max(W / img.width, H / img.height) * zoom;
      var dw = img.width * scale, dh = img.height * scale;
      var dx = (W - dw) / 2 + ($('panX').value / 100) * W * 0.5;
      var dy = (H - dh) / 2 + ($('panY').value / 100) * H * 0.5;
      ctx.drawImage(img, dx, dy, dw, dh);
    }
    var px = ctx.getImageData(0, 0, W, H).data;
    var gray = new Float32Array(W * H);
    for (var i = 0; i < W * H; i++) {
      gray[i] = 0.299 * px[i * 4] + 0.587 * px[i * 4 + 1] + 0.114 * px[i * 4 + 2];
    }
    photo.frame = C.ditherTo1Bit(gray, W, H, {
      brightness: +$('brightness').value,
      contrast: +$('contrast').value,
      invert: $('invert').checked
    });
    return photo.frame;
  }
  function drawFrameTo(canvas, frame) {
    canvas.width = W; canvas.height = H;
    var ctx = canvas.getContext('2d');
    var img = new ImageData(C.frameToRGBA(frame, W, H), W, H);
    ctx.putImageData(img, 0, 0);
  }
  function refreshPreview() {
    if (state.selected < 0) return;
    var photo = state.photos[state.selected];
    renderPhotoFrame(photo);
    drawFrameTo($('preview'), photo.frame);
    renderThumbs();
  }
  function renderThumbs() {
    var box = $('thumbs'); box.innerHTML = '';
    state.photos.forEach(function (p, i) {
      var fig = document.createElement('figure');
      if (i === state.selected) fig.className = 'sel';
      var cv = document.createElement('canvas'); cv.width = W; cv.height = H;
      renderPhotoFrame(p);
      drawFrameTo(cv, p.frame);
      var cap = document.createElement('figcaption');
      cap.textContent = (i + 1) + '. ' + p.name;
      var del = document.createElement('button');
      del.textContent = '刪除'; del.className = 'ghost';
      del.style.padding = '2px 10px';
      del.onclick = function (e) {
        e.stopPropagation();
        state.photos.splice(i, 1);
        state.schedule = state.schedule.filter(function (s) { return s.photoIndex !== i; });
        state.selected = Math.min(state.selected, state.photos.length - 1);
        refreshPreview(); renderThumbs(); updateConfigPreview();
      };
      fig.appendChild(cv); fig.appendChild(cap); fig.appendChild(del);
      fig.onclick = function () { state.selected = i; refreshPreview(); };
      box.appendChild(fig);
    });
  }
  function addPhotoFiles(files) {
    Array.from(files).forEach(function (file) {
      if (!file.type.startsWith('image/')) return;
      createImageBitmap(file).then(function (bmp) {
        state.photos.push({ name: file.name.replace(/\.[^.]+$/, ''), img: bmp, frame: null, kind: 'photo' });
        state.selected = state.photos.length - 1;
        refreshPreview(); updateConfigPreview();
      }).catch(function () { alert('讀不到這張照片：' + file.name); });
    });
  }
  var drop = $('drop');
  drop.onclick = function () { $('photoInput').click(); };
  $('photoInput').onchange = function (e) { addPhotoFiles(e.target.files); };
  ['dragover', 'dragenter'].forEach(function (ev) {
    drop.addEventListener(ev, function (e) { e.preventDefault(); drop.classList.add('drag'); });
  });
  ['dragleave', 'drop'].forEach(function (ev) {
    drop.addEventListener(ev, function (e) { e.preventDefault(); drop.classList.remove('drag'); });
  });
  drop.addEventListener('drop', function (e) { addPhotoFiles(e.dataTransfer.files); });
  ['zoom', 'panX', 'panY', 'brightness', 'contrast', 'invert'].forEach(function (id) {
    $(id).addEventListener('input', refreshPreview);
  });

  $('addSchedule').onclick = function () {
    var date = $('schedDate').value.trim();
    if (state.selected < 0) { alert('先選一張照片'); return; }
    if (!/^\d{2}-\d{2}$/.test(date)) { alert('日期格式要是 MM-DD，例如 12-25'); return; }
    state.schedule.push({ date: date, label: $('schedLabel').value.trim(), photoIndex: state.selected });
    renderSchedule(); updateConfigPreview();
  };
  function renderSchedule() {
    $('scheduleList').innerHTML = state.schedule.map(function (s, i) {
      return s.date + ' → 照片 ' + (s.photoIndex + 1) + (s.label ? '（' + s.label + '）' : '') +
        ' <a href="#" data-i="' + i + '">移除</a>';
    }).join('<br>');
    $('scheduleList').querySelectorAll('a').forEach(function (a) {
      a.onclick = function (e) {
        e.preventDefault();
        state.schedule.splice(+a.dataset.i, 1);
        renderSchedule(); updateConfigPreview();
      };
    });
  }

  /* ---------- lost card ---------- */
  function wrapText(ctx, text, x, y, maxW, lineH) {
    var line = '';
    for (var i = 0; i < text.length; i++) {
      if (ctx.measureText(line + text[i]).width > maxW && line) {
        ctx.fillText(line, x, y); y += lineH; line = '';
      }
      line += text[i];
    }
    if (line) { ctx.fillText(line, x, y); y += lineH; }
    return y;
  }
  var lostCanvas = document.createElement('canvas');
  function renderLost() {
    lostCanvas.width = W; lostCanvas.height = H;
    var ctx = lostCanvas.getContext('2d');
    ctx.fillStyle = '#fff'; ctx.fillRect(0, 0, W, H);
    ctx.strokeStyle = '#000'; ctx.lineWidth = 6; ctx.strokeRect(14, 14, W - 28, H - 28);
    ctx.fillStyle = '#000'; ctx.textAlign = 'center';
    ctx.font = 'bold 64px "Noto Sans TC", sans-serif';
    ctx.fillText('撿到請聯絡我', W / 2, 110);
    ctx.font = '32px "Noto Sans TC", sans-serif';
    ctx.fillText('LOST & FOUND', W / 2, 158);
    var y = 240;
    ctx.font = 'bold 52px "Noto Sans TC", sans-serif';
    if ($('ownerName').value) { y = wrapText(ctx, $('ownerName').value, W / 2, y, W - 90, 62); }
    ctx.font = 'bold 46px sans-serif';
    if ($('ownerPhone').value) { y = wrapText(ctx, $('ownerPhone').value, W / 2, y + 8, W - 70, 56); }
    ctx.font = '30px sans-serif';
    if ($('ownerEmail').value) { y = wrapText(ctx, $('ownerEmail').value, W / 2, y + 4, W - 70, 40); }
    ctx.font = '34px "Noto Sans TC", sans-serif';
    if ($('ownerMessage').value) { y = wrapText(ctx, $('ownerMessage').value, W / 2, y + 10, W - 90, 44); }
    // QR code
    var qrText = $('ownerUrl').value.trim() ||
      ($('ownerPhone').value ? 'tel:' + $('ownerPhone').value.replace(/[\s-]/g, '') : '');
    if (qrText && typeof qrcode !== 'undefined') {
      try {
        var qr = qrcode(0, 'M'); qr.addData(qrText); qr.make();
        var n = qr.getModuleCount(), size = 230, cell = size / n;
        var qx = (W - size) / 2, qy = H - size - 90;
        ctx.fillStyle = '#fff'; ctx.fillRect(qx - 12, qy - 12, size + 24, size + 24);
        ctx.fillStyle = '#000';
        for (var r = 0; r < n; r++) for (var c = 0; c < n; c++) {
          if (qr.isDark(r, c)) ctx.fillRect(qx + c * cell, qy + r * cell, cell + 0.5, cell + 0.5);
        }
        ctx.font = '26px "Noto Sans TC", sans-serif';
        ctx.fillText('掃我聯絡主人', W / 2, H - 48);
      } catch (e) { /* QR too long; text card still works */ }
    }
    var frame = canvasToFrame(lostCanvas);
    drawFrameTo($('lostPreview'), frame);
    return frame;
  }
  function canvasToFrame(canvas) {
    var ctx = canvas.getContext('2d', { willReadFrequently: true });
    var px = ctx.getImageData(0, 0, W, H).data;
    var gray = new Float32Array(W * H);
    for (var i = 0; i < W * H; i++) gray[i] = px[i * 4];
    return C.ditherTo1Bit(gray, W, H, { threshold: 160 });
  }
  ['ownerName', 'ownerPhone', 'ownerEmail', 'ownerMessage', 'ownerUrl'].forEach(function (id) {
    $(id).addEventListener('input', function () { renderLost(); updateConfigPreview(); });
  });
  $('renderLost').onclick = renderLost;

  /* ---------- info cards ---------- */
  function renderInfoCard() {
    var cv = document.createElement('canvas'); cv.width = W; cv.height = H;
    var ctx = cv.getContext('2d');
    ctx.fillStyle = '#fff'; ctx.fillRect(0, 0, W, H);
    ctx.strokeStyle = '#000'; ctx.lineWidth = 5; ctx.strokeRect(14, 14, W - 28, H - 28);
    ctx.fillStyle = '#000'; ctx.textAlign = 'center';
    var type = $('cardType').value, title = $('cardTitle').value.trim();
    var now = new Date();
    if (type === 'date') {
      ctx.font = 'bold 54px "Noto Sans TC", sans-serif';
      ctx.fillText(title || '今天', W / 2, 150);
      ctx.font = 'bold 150px sans-serif';
      ctx.fillText((now.getMonth() + 1) + '/' + now.getDate(), W / 2, 360);
      ctx.font = '44px "Noto Sans TC", sans-serif';
      ctx.fillText(now.getFullYear() + ' 年 · 星期' + '日一二三四五六'[now.getDay()], W / 2, 450);
    } else if (type === 'countdown') {
      var target = $('cardDate').value ? new Date($('cardDate').value + 'T00:00:00') : null;
      var days = target ? Math.ceil((target - new Date(now.toDateString())) / 86400000) : NaN;
      ctx.font = 'bold 54px "Noto Sans TC", sans-serif';
      ctx.fillText(title || '倒數日', W / 2, 170);
      ctx.font = 'bold 190px sans-serif';
      ctx.fillText(isNaN(days) ? '?' : String(days), W / 2, 420);
      ctx.font = '44px "Noto Sans TC", sans-serif';
      ctx.fillText(isNaN(days) ? '請選目標日期' : (days >= 0 ? '天後' : '天前'), W / 2, 510);
      if (target) { ctx.font = '36px sans-serif'; ctx.fillText($('cardDate').value, W / 2, 580); }
    } else {
      ctx.font = 'bold 54px "Noto Sans TC", sans-serif';
      ctx.fillText(title || '待辦清單', W / 2, 130);
      ctx.textAlign = 'left';
      ctx.font = '40px "Noto Sans TC", sans-serif';
      var items = $('cardTodo').value.split('\n').filter(function (s) { return s.trim(); });
      var y = 230;
      items.slice(0, 10).forEach(function (item) {
        ctx.strokeRect(60, y - 32, 34, 34);
        ctx.fillText(item.trim(), 120, y, W - 160);
        y += 72;
      });
    }
    ctx.textAlign = 'center';
    ctx.font = '26px sans-serif';
    ctx.fillText('XTEINK-Tag', W / 2, H - 48);
    drawFrameTo($('cardPreview'), canvasToFrame(cv));
    return cv;
  }
  $('renderCard').onclick = function () {
    var cv = renderInfoCard();
    state.photos.push({ name: 'info-card-' + (state.photos.length + 1), canvas: cv, frame: null, kind: 'card' });
    state.selected = state.photos.length - 1;
    refreshPreview(); updateConfigPreview();
    $('cardMsg').textContent = '已加入相簿（第 ' + state.photos.length + ' 張），下載 SD 包時會一起打包。';
  };

  /* ---------- keys ---------- */
  $('genKeys').onclick = function () {
    var n = Math.max(1, Math.min(64, +$('keyCount').value || 16));
    $('keyMsg').textContent = '產生中…（瀏覽器本機運算）';
    setTimeout(function () {
      state.keypairs = [];
      for (var i = 0; i < n; i++) {
        state.keypairs.push(C.p224GenerateKeypair(function (len) {
          return crypto.getRandomValues(new Uint8Array(len));
        }));
      }
      $('downloadKeys').disabled = false;
      $('keyMsg').innerHTML = '已產生 ' + n + ' 把金鑰。公鑰會寫進 config.json；<strong>請立刻下載私鑰備份</strong>，' +
        '私鑰遺失就查不到位置，也不要把備份傳給任何人。第一把公鑰：<code>' +
        state.keypairs[0].publicHex.slice(0, 24) + '…</code>';
      updateConfigPreview();
    }, 30);
  };
  $('downloadKeys').onclick = function () {
    download('xteink-tag-private-keys-backup.json', JSON.stringify({
      warning: 'PRIVATE KEYS - keep secret. Anyone with these can decrypt your tag location reports.',
      created: new Date().toISOString(),
      keys: state.keypairs.map(function (k) {
        return { privateHex: k.privateHex, publicHex: k.publicHex, publicBase64: k.publicBase64 };
      })
    }, null, 2), 'application/json');
  };

  /* ---------- config + SD pack ---------- */
  function buildConfig() {
    var cfg = C.defaultConfig();
    cfg.device = device;
    cfg.owner = {
      name: $('ownerName').value.trim(), phone: $('ownerPhone').value.trim(),
      email: $('ownerEmail').value.trim(), message: $('ownerMessage').value.trim(),
      url: $('ownerUrl').value.trim()
    };
    cfg.photos.album = ($('albumName').value.trim() || 'default').replace(/[^\w\-]/g, '-');
    cfg.photos.shuffle = $('shuffle').checked;
    cfg.photos.autoRotateMinutes = Math.max(0, +$('autoRotate').value || 0);
    cfg.schedule = state.schedule.map(function (s) {
      return { date: s.date, file: 'schedule/' + s.date + '.bin', label: s.label || '' };
    });
    cfg.tracking.enabled = $('trackingOn').checked;
    cfg.tracking.publicKeysHex = state.keypairs.map(function (k) { return k.publicHex; });
    var eid = $('fmdnEid').value.trim().toLowerCase();
    if (eid) cfg.tracking.fmdnEidHex = eid;
    cfg.gestures.shakeNext = $('shakeNext').checked;
    cfg.display.showBattery = $('showBattery').checked;
    cfg.display.showClock = $('showClock').checked;
    return cfg;
  }
  function updateConfigPreview() {
    $('configPreview').textContent = JSON.stringify(buildConfig(), null, 2);
  }
  ['albumName', 'shuffle', 'autoRotate', 'showBattery', 'showClock', 'shakeNext', 'trackingOn', 'fmdnEid']
    .forEach(function (id) { $(id).addEventListener('input', updateConfigPreview); });

  $('downloadConfig').onclick = function () {
    download('config.json', JSON.stringify(buildConfig(), null, 2), 'application/json');
  };
  $('downloadPack').onclick = function () {
    var cfg = buildConfig();
    var errors = C.validateConfig(cfg);
    if (cfg.tracking.fmdnEidHex && !/^[0-9a-f]{40}$/.test(cfg.tracking.fmdnEidHex)) {
      errors.push('FMDN EID 必須是 40 個 hex 字元');
    }
    if (errors.length) { $('packMsg').textContent = '設定有誤：' + errors.join('；'); return; }
    if (!state.photos.length) {
      if (!confirm('還沒有照片，SD 包只有遺失卡與設定。要繼續嗎？')) return;
    }
    var files = [];
    var enc = new TextEncoder();
    files.push({ name: 'xteink-tag/config.json', data: enc.encode(JSON.stringify(cfg, null, 2)) });
    state.photos.forEach(function (p, i) {
      if (!p.frame) renderPhotoFrame(p);
      var num = String(i + 1).padStart(3, '0');
      files.push({ name: 'xteink-tag/albums/' + cfg.photos.album + '/' + num + '.bin', data: p.frame });
    });
    state.schedule.forEach(function (s) {
      var p = state.photos[s.photoIndex];
      if (p) {
        if (!p.frame) renderPhotoFrame(p);
        files.push({ name: 'xteink-tag/schedule/' + s.date + '.bin', data: p.frame });
      }
    });
    files.push({ name: 'xteink-tag/lost.bin', data: renderLost() });
    files.push({
      name: 'xteink-tag/README.txt',
      data: enc.encode('XTEINK-Tag SD pack\n把 xteink-tag 資料夾放到 microSD 根目錄，插回 X3。\n' +
        '長按按鈕=遺失卡，雙擊=下一張，搖晃=下一張，五連按=暫停/恢復定位。\n')
    });
    download('xteink-tag-sd-pack.zip', C.makeZip(files), 'application/zip');
    $('packMsg').textContent = '已下載：' + state.photos.length + ' 張照片 + 遺失卡 + config.json。解壓到 SD 卡根目錄即可。' +
      (state.keypairs.length ? '' : '（提醒：尚未產生定位金鑰，定位廣播不會啟用。）');
  };

  /* ---------- WebSerial flashing (esptool-js) ---------- */
  $('fetchRelease').onclick = function () {
    $('binMsg').textContent = '向 GitHub 查詢最新 Release…';
    fetch('https://api.github.com/repos/voidful/XTEINK-Tag/releases/latest')
      .then(function (r) { if (!r.ok) throw new Error('HTTP ' + r.status); return r.json(); })
      .then(function (rel) {
        var asset = (rel.assets || []).find(function (a) { return a.name.endsWith('.bin') && a.name.indexOf(device) >= 0; }) || (rel.assets || []).find(function (a) { return a.name.endsWith('.bin'); });
        if (!asset) throw new Error('Release 裡沒有 .bin');
        return fetch(asset.browser_download_url).then(function (r) {
          if (!r.ok) throw new Error('下載失敗 HTTP ' + r.status);
          return r.arrayBuffer();
        }).then(function (buf) {
          state.firmware = new Uint8Array(buf);
          state.firmwareName = asset.name + ' (' + rel.tag_name + ')';
          $('binMsg').textContent = '已取得固件：' + state.firmwareName + '，' + state.firmware.length + ' bytes';
          updateFlashBtn();
        });
      })
      .catch(function (e) {
        $('binMsg').textContent = '抓不到 Release（' + e.message + '）。可以改上傳自己編譯的 .bin，或用下面 AI 工具流程。';
      });
  };
  $('binInput').onchange = function (e) {
    var f = e.target.files[0];
    if (!f) return;
    f.arrayBuffer().then(function (buf) {
      state.firmware = new Uint8Array(buf);
      state.firmwareName = f.name;
      $('binMsg').textContent = '已載入 ' + f.name + '，' + state.firmware.length + ' bytes';
      updateFlashBtn();
    });
  };
  function updateFlashBtn() {
    var preOk = Array.from(document.querySelectorAll('.preCheck')).every(function (c) { return c.checked; });
    $('flashBtn').disabled = !(state.firmware && $('flashAck').checked && preOk);
  }
  $('flashAck').onchange = updateFlashBtn;
  document.querySelectorAll('.preCheck').forEach(function (c) { c.onchange = updateFlashBtn; });

  $('flashBtn').onclick = function () {
    if (!('serial' in navigator)) {
      alert('這個瀏覽器不支援 WebSerial，請用桌面版 Chrome / Edge。');
      return;
    }
    var log = $('flashLog'); log.hidden = false; log.textContent = '';
    var bar = $('flashProgress'); bar.hidden = false; bar.value = 0;
    var terminal = {
      clean: function () {},
      writeLine: function (d) { log.textContent += d + '\n'; log.scrollTop = log.scrollHeight; },
      write: function (d) { log.textContent += d; }
    };
    import('https://unpkg.com/@espressif/esptool-js/bundle.js').then(function (mod) {
      return navigator.serial.requestPort().then(function (port) {
        var transport = new mod.Transport(port, true);
        var loader = new mod.ESPLoader({
          transport: transport, baudrate: 460800, terminal: terminal, debugLogging: false
        });
        return loader.main().then(function (chip) {
          terminal.writeLine('偵測到晶片：' + chip);
          if (!/ESP32-C3/i.test(chip)) {
            throw new Error('這不是 ESP32-C3（' + chip + '），已中止，避免刷錯裝置。');
          }
          return loader.writeFlash({
            fileArray: [{ data: state.firmware, address: 0x10000 }],
            flashMode: 'dio', flashFreq: '40m', flashSize: '16MB',
            eraseAll: false, compress: true,
            reportProgress: function (idx, written, total) {
              bar.value = Math.round(written / total * 100);
            }
          });
        }).then(function () {
          return loader.after('hard_reset');
        }).then(function () {
          bar.value = 100;
          terminal.writeLine('刷入完成！裝置重開後應顯示第一張照片。若螢幕沒反應，先按電源鍵，再看 README 疑難排解。');
        });
      });
    }).catch(function (e) {
      terminal.writeLine('刷機失敗：' + (e && e.message ? e.message : e));
      terminal.writeLine('常見原因：鎖版機（USB 刷機被 eFuse 鎖死）、2-pin 充電線沒有資料線、序列埠被其他程式占用。');
    });
  };

  /* ---------- AI prompt ---------- */
  $('genPrompt').onclick = function () {
    var cfg = buildConfig();
    var prompt = [
      '請幫我把 XTEINK-Tag 固件刷進我的 Xteink 閱星瞳 ' + DEVICES[device].name + '（ESP32-C3，裝置代號 ' + device + '）。',
      '',
      '1. Clone https://github.com/voidful/XTEINK-Tag，先讀 repo 根目錄的 AGENTS.md 並照它做。',
      '2. 先確認我的機器不是鎖版機：問我購買通路（官網直購海外版可刷；中國市場/第三方通路可能 eFuse 鎖死 USB 刷機）。',
      '   若疑似鎖版，停下來告訴我，不要硬刷。',
      '3. 用 scripts/build.sh ' + device + ' 編譯（PlatformIO），確認編譯成功並回報固件大小。刷機用 scripts/flash.sh ' + device + ' <port>，不要刷錯裝置的 .bin。',
      '4. 我已在網頁設定好：相簿「' + cfg.photos.album + '」、照片 ' + state.photos.length + ' 張、' +
        '定位金鑰 ' + cfg.tracking.publicKeysHex.length + ' 把（公鑰在 config.json，私鑰不在 repo 裡，不要跟我要私鑰）、' +
        '自動輪播 ' + cfg.photos.autoRotateMinutes + ' 分鐘、日期照片 ' + cfg.schedule.length + ' 張。',
      '   我會把網頁下載的 xteink-tag-sd-pack.zip 解壓到 SD 卡；若需要，你可以檢查 config.json 格式是否正確。',
      '5. 用 scripts/flash.sh 只刷 app 分區（0x10000），保留原廠 bootloader。刷之前先列出序列埠讓我確認。',
      '6. 刷完開 serial monitor 看開機 log，確認：SD 掛載、照片數、面板型號（UC8253/UC8279）、',
      '   電量、定位廣播啟動。把 log 重點回報給我；若面板沒畫面，依 docs/HARDWARE.md 疑難排解。',
      '7. 最後教我驗證：雙擊換圖、長按遺失卡、五連按暫停定位（螢幕下方出現 LOC OFF）。'
    ].join('\n');
    $('promptOut').textContent = prompt;
    $('copyPrompt').disabled = false;
  };
  $('copyPrompt').onclick = function () {
    navigator.clipboard.writeText($('promptOut').textContent).then(function () {
      $('copyPrompt').textContent = '已複製！';
      setTimeout(function () { $('copyPrompt').textContent = '複製 prompt'; }, 2000);
    });
  };

  /* ---------- near find (WebBluetooth) ---------- */
  var BLINK_SERVICE = '9e5f0001-1c2a-4b3d-8e4f-000000000001';
  var BLINK_CHAR = '9e5f0002-1c2a-4b3d-8e4f-000000000001';
  function rssiToPct(rssi) {
    // -40 dBm (touching) .. -95 dBm (far)
    return Math.max(0, Math.min(100, Math.round((rssi + 95) / 55 * 100)));
  }
  $('scanBtn').onclick = function () {
    if (!navigator.bluetooth) {
      $('findMsg').textContent = '這個瀏覽器不支援 WebBluetooth，請用桌面版 Chrome / Edge。';
      return;
    }
    $('findMsg').textContent = '掃描中…請在彈出視窗選名稱為 XTEINK-Tag 的裝置（掃不到就按一下裝置電源鍵喚醒它）。';
    navigator.bluetooth.requestDevice({
      filters: [{ namePrefix: 'XTEINK' }],
      optionalServices: [BLINK_SERVICE]
    }).then(function (device) {
      state.bleDevice = device;
      $('findMsg').textContent = '已選裝置：' + (device.name || device.id) + '，連線中…';
      if (device.watchAdvertisements) {
        device.addEventListener('advertisementreceived', function (ev) {
          if (ev.rssi != null) {
            $('rssiBar').style.width = rssiToPct(ev.rssi) + '%';
            $('findMsg').textContent = '訊號 ' + ev.rssi + ' dBm（條越滿越近；-50 以上就是手邊了）';
          }
        });
        device.watchAdvertisements().catch(function () {});
      }
      return device.gatt.connect();
    }).then(function (server) {
      return server.getPrimaryService(BLINK_SERVICE);
    }).then(function (svc) {
      return svc.getCharacteristic(BLINK_CHAR);
    }).then(function (ch) {
      state.bleChar = ch;
      $('blinkBtn').disabled = false;
      $('findMsg').textContent = '已連線！按「閃爍螢幕」讓它黑白閃爍找自己。';
    }).catch(function (e) {
      $('findMsg').textContent = '掃描/連線失敗：' + e.message + '（裝置深度睡眠時廣播間歇，按電源鍵喚醒再試）';
    });
  };
  $('blinkBtn').onclick = function () {
    if (!state.bleChar) return;
    state.bleChar.writeValue(new Uint8Array([0x01])).then(function () {
      $('findMsg').textContent = '已送出閃爍指令，電子墨水刷新需要幾秒，盯著看哪塊螢幕在閃。';
    }).catch(function (e) { $('findMsg').textContent = '送出失敗：' + e.message; });
  };

  /* ---------- device selector ---------- */
  function setDevice(d) {
    device = d;
    W = DEVICES[d].w; H = DEVICES[d].h;
    document.querySelectorAll('.deviceBtn').forEach(function (b) {
      b.style.borderColor = b.dataset.device === d ? 'var(--red)' : '';
      b.style.background = b.dataset.device === d ? '#fdf3dd' : '';
    });
    $('deviceName').textContent = DEVICES[d].name;
    $('deviceMsg').innerHTML = '目前裝置：<strong>' + DEVICES[d].name + '</strong>（' + W + '×' + H + '）· ' + DEVICES[d].note +
      (DEVICES[d].shake ? '' : '。搖晃換圖與日期照片在 X4 不可用，已自動停用。');
    document.querySelectorAll('.panelSize').forEach(function (el) { el.textContent = W + '×' + H; });
    $('shakeNext').disabled = !DEVICES[d].shake;
    if (!DEVICES[d].shake) $('shakeNext').checked = false;
    state.photos.forEach(function (p) { p.frame = null; });
    state.firmware = null; state.firmwareName = '';
    $('binMsg').textContent = '已切換裝置，請重新抓取 ' + DEVICES[d].name + ' 的固件 .bin。';
    updateFlashBtn();
    renderLost(); renderInfoCard(); refreshPreview(); renderThumbs(); updateConfigPreview();
  }
  document.querySelectorAll('.deviceBtn').forEach(function (b) {
    b.onclick = function () { setDevice(b.dataset.device); };
  });

  /* ---------- device detect (WebSerial chip check) ---------- */
  $('detectBtn').onclick = function () {
    if (!('serial' in navigator)) {
      $('detectMsg').textContent = '這個瀏覽器不支援 WebSerial，請用桌面版 Chrome / Edge，並手動選裝置。';
      return;
    }
    $('detectMsg').textContent = '連接中…請選裝置的序列埠。';
    import('https://unpkg.com/@espressif/esptool-js/bundle.js').then(function (mod) {
      return navigator.serial.requestPort().then(function (port) {
        var transport = new mod.Transport(port, true);
        var loader = new mod.ESPLoader({ transport: transport, baudrate: 115200, debugLogging: false });
        return loader.main().then(function (chip) {
          $('detectMsg').innerHTML = '偵測到晶片：<strong>' + chip + '</strong>。' +
            (/ESP32-C3/i.test(chip)
              ? 'X3 與 X4 都是 ESP32-C3，序列埠分不出型號——請用外觀確認：X3 較小、磁吸 pogo pin 充電；X4 較大、USB-C。選錯只會面板不工作，不會損壞，重刷正確版即可。'
              : '這不是 X3/X4（ESP32-C3），請勿刷入。');
          return transport.disconnect();
        });
      });
    }).catch(function (e) {
      $('detectMsg').textContent = '偵測失敗：' + e.message + '（看不到裝置先換線/換孔，再懷疑鎖版）';
    });
  };

  /* ---------- init ---------- */
  renderLost();
  renderInfoCard();
  updateConfigPreview();
  // Starter preview so the slide frame is not blank.
  var cv = document.createElement('canvas'); cv.width = W; cv.height = H;
  var ctx = cv.getContext('2d');
  var grad = ctx.createLinearGradient(0, 0, 0, H);
  grad.addColorStop(0, '#888'); grad.addColorStop(0.55, '#ddd'); grad.addColorStop(1, '#555');
  ctx.fillStyle = grad; ctx.fillRect(0, 0, W, H);
  ctx.fillStyle = '#222'; ctx.textAlign = 'center';
  ctx.font = 'bold 56px "Noto Sans TC", sans-serif';
  ctx.fillText('上傳你的照片', W / 2, H / 2 - 20);
  ctx.font = '34px "Noto Sans TC", sans-serif';
  ctx.fillText('528 × 792 黑白抖動預覽', W / 2, H / 2 + 40);
  drawFrameTo($('preview'), canvasToFrame(cv));
})();
