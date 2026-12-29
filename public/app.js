(() => {
  /* =====================================================================
   * Offline QR Code SVG generator (Byte mode, ECC Level L, Versions 1..5)
   * Pure JS, zero external network dependencies.
   * ===================================================================== */
  const QR = (() => {
    const EXP = new Uint8Array(512);
    const LOG = new Uint8Array(256);
    let x = 1;
    for (let i = 0; i < 255; i++) {
      EXP[i] = x;
      LOG[x] = i;
      x <<= 1;
      if (x & 0x100) x ^= 0x11d;
    }
    for (let i = 255; i < 512; i++) EXP[i] = EXP[i - 255];

    const gfMul = (a, b) => (a === 0 || b === 0 ? 0 : EXP[LOG[a] + LOG[b]]);

    function rsGenPoly(ecLen) {
      let p = [1];
      for (let i = 0; i < ecLen; i++) {
        const next = new Array(p.length + 1).fill(0);
        const factor = EXP[i];
        for (let j = 0; j < p.length; j++) {
          next[j] ^= p[j];
          next[j + 1] ^= gfMul(p[j], factor);
        }
        p = next;
      }
      return p;
    }

    function rsRemainder(data, ecLen) {
      const gen = rsGenPoly(ecLen);
      const res = new Uint8Array(data.length + ecLen);
      res.set(data);
      for (let i = 0; i < data.length; i++) {
        const coef = res[i];
        if (coef !== 0) {
          for (let j = 1; j < gen.length; j++) {
            res[i + j] ^= gfMul(gen[j], coef);
          }
        }
      }
      return res.slice(data.length);
    }

    // Single-block ECC-L specs for Versions 1..5
    const SPECS = [
      null,
      { size: 21, dataBytes: 19, ecBytes: 7, align: [] },
      { size: 25, dataBytes: 34, ecBytes: 10, align: [6, 18] },
      { size: 29, dataBytes: 55, ecBytes: 15, align: [6, 22] },
      { size: 33, dataBytes: 80, ecBytes: 20, align: [6, 26] },
      { size: 37, dataBytes: 108, ecBytes: 26, align: [6, 30] },
    ];

    function bchFormat(mask) {
      // ECC L = 01 (bits 14..13), mask = 3 bits (12..10)
      const data = (1 << 13) | (mask << 10);
      let rem = data;
      for (let i = 14; i >= 10; i--) {
        if ((rem >>> i) & 1) rem ^= 0x537 << (i - 10);
      }
      return (data | rem) ^ 0x5412;
    }

    function encodeBytes(bytes) {
      let ver = 0;
      for (let v = 1; v < SPECS.length; v++) {
        if (bytes.length <= SPECS[v].dataBytes - 2) {
          ver = v;
          break;
        }
      }
      if (!ver) return null;
      const spec = SPECS[ver];
      const bits = [];
      const push = (val, len) => {
        for (let i = len - 1; i >= 0; i--) bits.push((val >>> i) & 1);
      };
      push(0b0100, 4); // byte mode
      push(bytes.length, 8);
      for (const b of bytes) push(b, 8);
      const totalBits = spec.dataBytes * 8;
      push(0, Math.min(4, totalBits - bits.length));
      while (bits.length % 8 !== 0) bits.push(0);

      const data = [];
      for (let i = 0; i < bits.length; i += 8) {
        let byte = 0;
        for (let j = 0; j < 8; j++) byte = (byte << 1) | bits[i + j];
        data.push(byte);
      }
      const pads = [0xec, 0x11];
      let pi = 0;
      while (data.length < spec.dataBytes) {
        data.push(pads[pi++ % 2]);
      }
      const ec = rsRemainder(new Uint8Array(data), spec.ecBytes);
      const all = [...data, ...ec];
      const allBits = [];
      for (const byte of all) {
        for (let i = 7; i >= 0; i--) allBits.push((byte >>> i) & 1);
      }
      return { ver, spec, allBits };
    }

    function buildMatrix(ver, spec) {
      const n = spec.size;
      const m = Array.from({ length: n }, () => new Array(n).fill(false));
      const fn = Array.from({ length: n }, () => new Array(n).fill(false));
      const setFn = (r, c, v) => {
        m[r][c] = !!v;
        fn[r][c] = true;
      };

      const drawFinder = (tr, tc) => {
        for (let dr = -1; dr <= 7; dr++) {
          for (let dc = -1; dc <= 7; dc++) {
            const r = tr + dr;
            const c = tc + dc;
            if (r < 0 || r >= n || c < 0 || c >= n) continue;
            const inBox = dr >= 0 && dr <= 6 && dc >= 0 && dc <= 6;
            const dark =
              inBox &&
              (dr === 0 ||
                dr === 6 ||
                dc === 0 ||
                dc === 6 ||
                (dr >= 2 && dr <= 4 && dc >= 2 && dc <= 4));
            setFn(r, c, dark);
          }
        }
      };

      drawFinder(0, 0);
      drawFinder(0, n - 7);
      drawFinder(n - 7, 0);

      for (let i = 8; i < n - 8; i++) {
        setFn(6, i, i % 2 === 0);
        setFn(i, 6, i % 2 === 0);
      }

      const al = spec.align;
      for (let i = 0; i < al.length; i++) {
        for (let j = 0; j < al.length; j++) {
          if (
            (i === 0 && j === 0) ||
            (i === 0 && j === al.length - 1) ||
            (i === al.length - 1 && j === 0)
          ) {
            continue;
          }
          const cr = al[i];
          const cc = al[j];
          for (let dr = -2; dr <= 2; dr++) {
            for (let dc = -2; dc <= 2; dc++) {
              const dist = Math.max(Math.abs(dr), Math.abs(dc));
              setFn(cr + dr, cc + dc, dist === 0 || dist === 2);
            }
          }
        }
      }

      // Reserve format info & dark module
      for (let i = 0; i <= 8; i++) {
        if (!fn[8][i]) setFn(8, i, false);
        if (!fn[i][8]) setFn(i, 8, false);
      }
      for (let i = n - 8; i < n; i++) {
        if (!fn[8][i]) setFn(8, i, false);
      }
      for (let i = n - 7; i < n; i++) {
        if (!fn[i][8]) setFn(i, 8, false);
      }
      setFn(4 * ver + 9, 8, true);

      return { m, fn };
    }

    function writeFormat(m, mask) {
      const n = m.length;
      const fmt = bchFormat(mask);
      for (let i = 0; i < 15; i++) {
        const bit = ((fmt >>> i) & 1) === 1;
        if (i < 6) m[i][8] = bit;
        else if (i < 8) m[i + 1][8] = bit;
        else m[n - 15 + i][8] = bit;

        if (i < 8) m[8][n - 1 - i] = bit;
        else if (i < 9) m[8][15 - i] = bit;
        else m[8][14 - i] = bit;
      }
      m[n - 8][8] = true;
    }

    function maskBit(mask, r, c) {
      switch (mask) {
        case 0: return (r + c) % 2 === 0;
        case 1: return r % 2 === 0;
        case 2: return c % 3 === 0;
        case 3: return (r + c) % 3 === 0;
        case 4: return (Math.floor(r / 2) + Math.floor(c / 3)) % 2 === 0;
        case 5: return ((r * c) % 2) + ((r * c) % 3) === 0;
        case 6: return (((r * c) % 2) + ((r * c) % 3)) % 2 === 0;
        case 7: return (((r + c) % 2) + ((r * c) % 3)) % 2 === 0;
        default: return false;
      }
    }

    function penalty(m) {
      const n = m.length;
      let score = 0;
      let dark = 0;
      for (let r = 0; r < n; r++) {
        let run = 1;
        for (let c = 0; c < n; c++) {
          if (m[r][c]) dark++;
          if (c > 0 && m[r][c] === m[r][c - 1]) {
            run++;
            if (run === 5) score += 3;
            else if (run > 5) score += 1;
          } else run = 1;
        }
      }
      for (let c = 0; c < n; c++) {
        let run = 1;
        for (let r = 1; r < n; r++) {
          if (m[r][c] === m[r - 1][c]) {
            run++;
            if (run === 5) score += 3;
            else if (run > 5) score += 1;
          } else run = 1;
        }
      }
      const pct = Math.abs((dark * 100) / (n * n) - 50);
      score += Math.floor(pct / 5) * 10;
      return score;
    }

    function generateMatrix(text) {
      const bytes = new TextEncoder().encode(text);
      const enc = encodeBytes(bytes);
      if (!enc) return null;
      const { ver, spec, allBits } = enc;
      const n = spec.size;
      let best = null;
      let bestScore = Infinity;

      for (let mask = 0; mask < 8; mask++) {
        const { m, fn } = buildMatrix(ver, spec);
        let bi = 0;
        let upward = true;
        for (let right = n - 1; right >= 1; right -= 2) {
          if (right === 6) right = 5;
          for (let vert = 0; vert < n; vert++) {
            const r = upward ? n - 1 - vert : vert;
            for (let j = 0; j < 2; j++) {
              const c = right - j;
              if (fn[r][c]) continue;
              const bit = bi < allBits.length ? allBits[bi++] === 1 : false;
              m[r][c] = maskBit(mask, r, c) ? !bit : bit;
            }
          }
          upward = !upward;
        }
        writeFormat(m, mask);
        const sc = penalty(m);
        if (sc < bestScore) {
          bestScore = sc;
          best = m;
        }
      }
      return best;
    }

    function toSvgString(text, color = "#09090b", opts = {}) {
      const matrix = generateMatrix(text);
      if (!matrix) return "";
      const quiet = 4;
      const w = matrix.length + quiet * 2;
      const frame = !!opts.frame;
      const round = !!opts.round;
      const h = frame ? w + 7 : w;
      let shapes = "";
      for (let r = 0; r < matrix.length; r++) {
        for (let c = 0; c < matrix.length; c++) {
          if (matrix[r][c]) {
            shapes += round
              ? `<circle cx="${c + quiet + 0.5}" cy="${r + quiet + 0.5}" r="0.46" fill="${color}"/>`
              : `M${c + quiet},${r + quiet}h1v1h-1z`;
          }
        }
      }
      const body = round ? shapes : `<path d="${shapes}" fill="${color}"/>`;
      const label = frame
        ? `<rect x="2" y="${w}" width="${w - 4}" height="5.5" rx="1.4" fill="${color}"/>` +
          `<text x="${w / 2}" y="${w + 3.85}" text-anchor="middle" fill="#ffffff" ` +
          `font-family="system-ui,sans-serif" font-size="3" font-weight="700" letter-spacing="0.35">SCAN ME</text>`
        : "";
      return (
        `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${w} ${h}" shape-rendering="${round ? "geometricPrecision" : "crispEdges"}">` +
        `<rect width="${w}" height="${h}" fill="#ffffff"/>` +
        body +
        label +
        `</svg>`
      );
    }

    return { toSvgString };
  })();

  /* =====================================================================
   * App State & DOM refs
   * ===================================================================== */
  const $ = (id) => document.getElementById(id);

  let allLinks = [];
  let activeStatus = "all";
  let selectedSlugs = new Set();
  let qrState = { url: "", slug: "", color: "#09090b" };

  const form = $("shorten-form");
  const urlInput = $("url-input");
  const slugInput = $("slug-input");
  const titleInput = $("title-input");
  const tagInput = $("tag-input");
  const expiresSelect = $("expires-select");
  const maxClicksInput = $("maxclicks-input");
  const utmSource = $("utm-source");
  const utmMedium = $("utm-medium");
  const utmCampaign = $("utm-campaign");
  const submitBtn = $("submit-btn");
  const formError = $("form-error");
  const resultBanner = $("result-banner");
  const resultLink = $("result-link");
  const linksList = $("links-list");
  const filterInput = $("filter-input");
  const tagFilter = $("tag-filter");
  const sortSelect = $("sort-select");
  const selectAll = $("select-all");
  const bulkBar = $("bulk-bar");
  const bulkCount = $("bulk-count");
  const toastRoot = $("toast-root");

  $("alias-prefix").textContent = `${window.location.host}/`;

  /* =====================================================================
   * Theme Management (Light-first default)
   * ===================================================================== */
  function applyTheme(theme) {
    document.documentElement.setAttribute("data-theme", theme);
    $("theme-icon-moon").classList.toggle("hidden", theme === "dark");
    $("theme-icon-sun").classList.toggle("hidden", theme !== "dark");
    try { localStorage.setItem("snipc-theme", theme); } catch {}
  }

  let savedTheme = "light";
  try { savedTheme = localStorage.getItem("snipc-theme") || "light"; } catch {}
  applyTheme(savedTheme);

  $("theme-toggle").addEventListener("click", () => {
    const cur = document.documentElement.getAttribute("data-theme");
    applyTheme(cur === "dark" ? "light" : "dark");
  });

  /* =====================================================================
   * Utilities
   * ===================================================================== */
  function toast(msg) {
    const el = document.createElement("div");
    el.className = "toast";
    el.textContent = msg;
    toastRoot.appendChild(el);
    setTimeout(() => {
      el.remove();
    }, 2400);
  }

  function showError(msg) {
    formError.textContent = msg;
    formError.classList.remove("hidden");
  }

  function clearError() {
    formError.textContent = "";
    formError.classList.add("hidden");
  }

  async function copyText(text, label = "Copied link to clipboard") {
    try {
      await navigator.clipboard.writeText(text);
    } catch {
      const ta = document.createElement("textarea");
      ta.value = text;
      ta.style.position = "fixed";
      ta.style.opacity = "0";
      document.body.appendChild(ta);
      ta.select();
      document.execCommand("copy");
      document.body.removeChild(ta);
    }
    toast(label);
  }

  function shortDate(iso) {
    if (!iso) return "";
    const d = new Date(iso);
    if (Number.isNaN(d.getTime())) return iso;
    return d.toLocaleDateString(undefined, { month: "short", day: "numeric", year: "numeric" });
  }

  function expiryLabel(iso) {
    if (!iso) return "";
    const diffMs = new Date(iso).getTime() - Date.now();
    if (Number.isNaN(diffMs)) return "";
    if (diffMs <= 0) return "Expired";
    const days = Math.ceil(diffMs / 86400000);
    if (days <= 1) return "Expires today";
    return `Exp. in ${days}d`;
  }

  function buildUrlWithUtm(rawUrl) {
    const src = utmSource.value.trim();
    const med = utmMedium.value.trim();
    const camp = utmCampaign.value.trim();
    if (!src && !med && !camp) return rawUrl;
    try {
      const u = new URL(rawUrl);
      if (src) u.searchParams.set("utm_source", src);
      if (med) u.searchParams.set("utm_medium", med);
      if (camp) u.searchParams.set("utm_campaign", camp);
      return u.toString();
    } catch {
      return rawUrl;
    }
  }

  function makeIconBtn(title, pathD, onClick, extraClass = "") {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = `icon-btn ${extraClass}`.trim();
    btn.title = title;
    btn.setAttribute("aria-label", title);
    btn.innerHTML =
      `<svg viewBox="0 0 24 24" width="15" height="15" fill="none" stroke="currentColor" ` +
      `stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">${pathD}</svg>`;
    btn.addEventListener("click", onClick);
    return btn;
  }

  /* =====================================================================
   * Navigation Views
   * ===================================================================== */
  const views = {
    links: $("view-links"),
    qr: $("view-qr"),
    analytics: $("view-analytics"),
    api: $("view-api"),
  };

  function switchView(target) {
    document.querySelectorAll(".nav-link").forEach((b) => {
      b.classList.toggle("active", b.dataset.view === target);
    });
    Object.entries(views).forEach(([k, el]) => {
      el.classList.toggle("hidden", k !== target);
    });
    if (target === "analytics") renderAnalytics();
    if (target !== "qr") stopQrCamera();
  }

  document.querySelectorAll(".nav-link").forEach((btn) => {
    btn.addEventListener("click", () => switchView(btn.dataset.view));
  });

  $("burn-after-read").addEventListener("change", () => {
    if ($("burn-after-read").checked) {
      maxClicksInput.value = "1";
      maxClicksInput.disabled = true;
    } else {
      maxClicksInput.disabled = false;
      if (maxClicksInput.value === "1") maxClicksInput.value = "";
    }
  });

  /* Options & UTM toggles */
  $("toggle-options-btn").addEventListener("click", () => {
    const panel = $("advanced-options");
    const open = panel.classList.toggle("hidden");
    $("toggle-options-btn").setAttribute("aria-expanded", String(!open));
    $("options-chevron").style.transform = open ? "" : "rotate(180deg)";
    if (open) $("utm-fields").classList.add("hidden");
  });

  $("toggle-utm-btn").addEventListener("click", () => {
    $("utm-fields").classList.toggle("hidden");
  });

  /* =====================================================================
   * Rendering Links & Analytics
   * ===================================================================== */
  function updateTagFilterOptions() {
    const prev = tagFilter.value;
    const tags = [...new Set(allLinks.map((l) => l.tag).filter(Boolean))].sort();
    tagFilter.textContent = "";
    const allOpt = document.createElement("option");
    allOpt.value = "";
    allOpt.textContent = "All tags";
    tagFilter.appendChild(allOpt);
    for (const t of tags) {
      const opt = document.createElement("option");
      opt.value = t;
      opt.textContent = t;
      tagFilter.appendChild(opt);
    }
    if (tags.includes(prev)) tagFilter.value = prev;
  }

  function getFilteredLinks() {
    const q = filterInput.value.trim().toLowerCase();
    const tag = tagFilter.value;
    let list = allLinks.filter((item) => {
      const st = item.status || (item.paused ? "paused" : "active");
      if (activeStatus !== "all" && st !== activeStatus) return false;
      if (tag && item.tag !== tag) return false;
      if (q) {
        const hay = `${item.slug} ${item.target_url} ${item.title || ""} ${item.tag || ""}`.toLowerCase();
        if (!hay.includes(q)) return false;
      }
      return true;
    });

    const sort = sortSelect.value;
    if (sort === "clicks") {
      list = [...list].sort((a, b) => (b.clicks || 0) - (a.clicks || 0));
    } else if (sort === "az") {
      list = [...list].sort((a, b) => a.slug.localeCompare(b.slug));
    }
    return list;
  }

  function updateBulkBar(filtered) {
    for (const s of [...selectedSlugs]) {
      if (!allLinks.some((l) => l.slug === s)) selectedSlugs.delete(s);
    }
    const count = selectedSlugs.size;
    bulkBar.classList.toggle("hidden", count === 0);
    bulkCount.textContent = `${count} selected`;
    selectAll.checked = filtered.length > 0 && filtered.every((l) => selectedSlugs.has(l.slug));
  }

  function renderMetrics() {
    const total = allLinks.length;
    const clicks = allLinks.reduce((s, l) => s + (l.clicks || 0), 0);
    const active = allLinks.filter((l) => (l.status || "active") === "active").length;
    const avg = total > 0 ? (clicks / total).toFixed(1) : "0";
    $("stat-links").textContent = String(total);
    $("stat-clicks").textContent = String(clicks);
    $("stat-active").textContent = String(active);
    $("stat-avg").textContent = avg;
  }

  function renderLinks() {
    renderMetrics();
    updateTagFilterOptions();
    const filtered = getFilteredLinks();
    updateBulkBar(filtered);

    linksList.textContent = "";
    if (filtered.length === 0) {
      const empty = document.createElement("div");
      empty.className = "empty-state";
      empty.textContent =
        allLinks.length === 0
          ? "No links yet. Paste a URL above to create your first short link."
          : "No links match the current filters.";
      linksList.appendChild(empty);
      return;
    }

    for (const item of filtered) {
      const st = item.status || (item.paused ? "paused" : "active");
      const row = document.createElement("div");
      row.className = "link-row";

      // Checkbox
      const colChk = document.createElement("div");
      colChk.className = "col-check";
      const chk = document.createElement("input");
      chk.type = "checkbox";
      chk.checked = selectedSlugs.has(item.slug);
      chk.setAttribute("aria-label", `Select /${item.slug}`);
      chk.addEventListener("change", () => {
        if (chk.checked) selectedSlugs.add(item.slug);
        else selectedSlugs.delete(item.slug);
        updateBulkBar(filtered);
      });
      colChk.appendChild(chk);

      // Slug block
      const slugBlock = document.createElement("div");
      slugBlock.className = "slug-block";
      const slugLine = document.createElement("div");
      slugLine.className = "slug-line";
      const a = document.createElement("a");
      a.className = "slug-link";
      a.href = `/${item.slug}`;
      a.target = "_blank";
      a.rel = "noopener noreferrer";
      a.textContent = `/${item.slug}`;
      a.addEventListener("click", () => setTimeout(loadLinks, 600));
      slugLine.appendChild(a);
      slugBlock.appendChild(slugLine);

      const meta = document.createElement("div");
      meta.className = "meta-line";
      const created = document.createElement("span");
      created.textContent = shortDate(item.created_at);
      meta.appendChild(created);
      if (item.tag) {
        const tg = document.createElement("span");
        tg.className = "tag-pill";
        tg.textContent = item.tag;
        meta.appendChild(tg);
      }
      if (item.expires_at) {
        const exp = document.createElement("span");
        exp.textContent = expiryLabel(item.expires_at);
        meta.appendChild(exp);
      }
      slugBlock.appendChild(meta);

      // Destination block
      const destBlock = document.createElement("div");
      destBlock.className = "dest-block";
      if (item.title) {
        const t = document.createElement("div");
        t.className = "dest-title";
        t.textContent = item.title;
        destBlock.appendChild(t);
      }
      const u = document.createElement("div");
      u.className = "dest-url";
      u.textContent = item.target_url;
      u.title = item.target_url;
      destBlock.appendChild(u);

      // Status badge
      const colStatus = document.createElement("div");
      colStatus.className = "col-status";
      const badge = document.createElement("span");
      badge.className = "status-badge";
      const dot = document.createElement("span");
      dot.className = `dot dot-${st}`;
      badge.appendChild(dot);
      badge.appendChild(document.createTextNode(st.charAt(0).toUpperCase() + st.slice(1)));
      colStatus.appendChild(badge);

      // Clicks block
      const colClicks = document.createElement("div");
      colClicks.className = "col-clicks";
      const num = document.createElement("div");
      num.className = "clicks-num";
      num.textContent = String(item.clicks || 0);
      colClicks.appendChild(num);
      if (item.max_clicks > 0) {
        const cap = document.createElement("div");
        cap.className = "clicks-cap";
        cap.textContent = `of ${item.max_clicks}`;
        colClicks.appendChild(cap);
        const bar = document.createElement("div");
        bar.className = "cap-bar";
        const fill = document.createElement("div");
        fill.className = "cap-bar-fill";
        fill.style.width = `${Math.min(100, ((item.clicks || 0) / item.max_clicks) * 100)}%`;
        bar.appendChild(fill);
        colClicks.appendChild(bar);
      }

      // Action icons
      const colActions = document.createElement("div");
      colActions.className = "col-actions";
      colActions.appendChild(
        makeIconBtn(
          "Copy short URL",
          '<rect x="9" y="9" width="13" height="13" rx="2"/><path d="M5 15H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v1"/>',
          () => copyText(item.short_url)
        )
      );
      colActions.appendChild(
        makeIconBtn(
          "QR code",
          '<rect x="3" y="3" width="7" height="7"/><rect x="14" y="3" width="7" height="7"/><rect x="3" y="14" width="7" height="7"/><path d="M14 14h3v3h-3zM18 18h3v3h-3zM18 14h3M14 20h3"/>',
          () => openQrModal(item.short_url, item.slug)
        )
      );
      colActions.appendChild(
        makeIconBtn(
          "Edit link",
          '<path d="M12 20h9"/><path d="M16.5 3.5a2.12 2.12 0 0 1 3 3L7 19l-4 1 1-4Z"/>',
          () => openEditModal(item)
        )
      );
      colActions.appendChild(
        makeIconBtn(
          item.paused ? "Resume link" : "Pause link",
          item.paused
            ? '<polygon points="6 4 20 12 6 20 6 4"/>'
            : '<rect x="6" y="4" width="4" height="16"/><rect x="14" y="4" width="4" height="16"/>',
          () => togglePause(item)
        )
      );
      colActions.appendChild(
        makeIconBtn(
          "Delete link",
          '<polyline points="3 6 5 6 21 6"/><path d="M19 6l-1 14H6L5 6m5 0V4h4v2"/>',
          () => deleteLink(item.slug),
          "danger"
        )
      );

      row.appendChild(colChk);
      row.appendChild(slugBlock);
      row.appendChild(destBlock);
      row.appendChild(colStatus);
      row.appendChild(colClicks);
      row.appendChild(colActions);
      linksList.appendChild(row);
    }
  }

  function renderAnalytics() {
    const totalClicks = allLinks.reduce((s, l) => s + (l.clicks || 0), 0);
    $("analytics-total-label").textContent = `${totalClicks} clicks total`;

    // Top links bar chart
    const topEl = $("top-links-chart");
    topEl.textContent = "";
    const top = [...allLinks].sort((a, b) => (b.clicks || 0) - (a.clicks || 0)).slice(0, 6);
    if (top.length === 0) {
      topEl.textContent = "Create some links to see click rankings.";
      topEl.classList.add("muted", "small");
    } else {
      topEl.classList.remove("muted", "small");
      const maxVal = Math.max(1, top[0].clicks || 0);
      for (const l of top) {
        const item = document.createElement("div");
        item.className = "bar-item";
        const lbl = document.createElement("div");
        lbl.className = "bar-label";
        lbl.textContent = `/${l.slug}`;
        const track = document.createElement("div");
        track.className = "bar-track";
        const fill = document.createElement("div");
        fill.className = "bar-fill";
        fill.style.width = `${((l.clicks || 0) / maxVal) * 100}%`;
        track.appendChild(fill);
        const val = document.createElement("div");
        val.className = "bar-val";
        val.textContent = String(l.clicks || 0);
        item.append(lbl, track, val);
        topEl.appendChild(item);
      }
    }

    // Tags chart
    const tagsEl = $("tags-chart");
    tagsEl.textContent = "";
    const counts = new Map();
    for (const l of allLinks) {
      const k = l.tag || "Untagged";
      counts.set(k, (counts.get(k) || 0) + 1);
    }
    const entries = [...counts.entries()].sort((a, b) => b[1] - a[1]).slice(0, 6);
    if (entries.length === 0) {
      tagsEl.textContent = "No tags yet.";
      tagsEl.classList.add("muted", "small");
    } else {
      tagsEl.classList.remove("muted", "small");
      const maxVal = Math.max(1, entries[0][1]);
      for (const [k, v] of entries) {
        const item = document.createElement("div");
        item.className = "bar-item";
        const lbl = document.createElement("div");
        lbl.className = "bar-label";
        lbl.textContent = k;
        const track = document.createElement("div");
        track.className = "bar-track";
        const fill = document.createElement("div");
        fill.className = "bar-fill";
        fill.style.width = `${(v / maxVal) * 100}%`;
        track.appendChild(fill);
        const val = document.createElement("div");
        val.className = "bar-val";
        val.textContent = String(v);
        item.append(lbl, track, val);
        tagsEl.appendChild(item);
      }
    }

    // Status breakdown
    const statusEl = $("status-breakdown");
    statusEl.textContent = "";
    const buckets = { active: 0, paused: 0, expired: 0 };
    for (const l of allLinks) {
      const s = l.status || "active";
      buckets[s] = (buckets[s] || 0) + 1;
    }
    for (const [k, v] of Object.entries(buckets)) {
      const tile = document.createElement("div");
      tile.className = "status-tile";
      const left = document.createElement("div");
      left.className = "status-tile-left";
      const dot = document.createElement("span");
      dot.className = `dot dot-${k}`;
      left.append(dot, document.createTextNode(k.charAt(0).toUpperCase() + k.slice(1)));
      const num = document.createElement("div");
      num.className = "status-tile-val";
      num.textContent = String(v);
      tile.append(left, num);
      statusEl.appendChild(tile);
    }
  }

  /* =====================================================================
   * API Operations
   * ===================================================================== */
  async function loadLinks() {
    try {
      const res = await fetch("/api/links", { cache: "no-store" });
      if (!res.ok) throw new Error();
      allLinks = await res.json();
      $("server-status").textContent = "Online";
      renderLinks();
      if (!views.analytics.classList.contains("hidden")) renderAnalytics();
    } catch {
      $("server-status").textContent = "Offline";
    }
  }

  async function togglePause(item) {
    try {
      const res = await fetch(`/api/links/${encodeURIComponent(item.slug)}`, {
        method: "PATCH",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ paused: !item.paused }),
      });
      if (res.ok) {
        toast(item.paused ? `Resumed /${item.slug}` : `Paused /${item.slug}`);
        await loadLinks();
      }
    } catch {
      toast("Failed to update link status");
    }
  }

  async function deleteLink(slug) {
    try {
      const res = await fetch(`/api/links/${encodeURIComponent(slug)}`, { method: "DELETE" });
      if (res.ok) {
        selectedSlugs.delete(slug);
        if (resultLink.dataset.slug === slug) resultBanner.classList.add("hidden");
        toast(`Deleted /${slug}`);
        await loadLinks();
      }
    } catch {
      toast("Failed to delete link");
    }
  }

  form.addEventListener("submit", async (e) => {
    e.preventDefault();
    clearError();
    const rawUrl = urlInput.value.trim();
    if (!rawUrl) {
      showError("Please paste a destination URL (starting with http:// or https://).");
      urlInput.focus();
      return;
    }

    const payload = {
      url: buildUrlWithUtm(rawUrl),
      slug: slugInput.value.trim(),
      title: titleInput.value.trim(),
      tag: tagInput.value.trim(),
      expires_days: parseInt(expiresSelect.value, 10) || 0,
      max_clicks: parseInt(maxClicksInput.value, 10) || 0,
    };

    submitBtn.disabled = true;
    submitBtn.textContent = "Creating...";
    try {
      const res = await fetch("/api/shorten", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify(payload),
      });
      const data = await res.json();
      if (!res.ok) {
        showError(data.error || "Could not create link.");
        return;
      }
      resultLink.href = `/${data.slug}`;
      resultLink.textContent = data.short_url;
      resultLink.dataset.slug = data.slug;
      resultBanner.classList.remove("hidden");
      urlInput.value = "";
      slugInput.value = "";
      titleInput.value = "";
      tagInput.value = "";
      expiresSelect.value = "0";
      maxClicksInput.value = "";
      maxClicksInput.disabled = false;
      $("burn-after-read").checked = false;
      utmSource.value = "";
      utmMedium.value = "";
      utmCampaign.value = "";
      toast(`Created /${data.slug}`);
      await loadLinks();
    } catch {
      showError("Network error. Is the SnipC server running?");
    } finally {
      submitBtn.disabled = false;
      submitBtn.textContent = "Create link";
    }
  });

  $("result-copy-btn").addEventListener("click", () => copyText(resultLink.textContent));
  $("result-qr-btn").addEventListener("click", () =>
    openQrModal(resultLink.textContent, resultLink.dataset.slug || "snipc")
  );

  /* Export CSV */
  $("export-btn").addEventListener("click", () => {
    window.location.href = "/api/export";
    toast("Exported snipc-links.csv");
  });

  /* Filters & Sorting */
  filterInput.addEventListener("input", renderLinks);
  tagFilter.addEventListener("change", renderLinks);
  sortSelect.addEventListener("change", renderLinks);

  document.querySelectorAll(".seg-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll(".seg-btn").forEach((b) => b.classList.remove("active"));
      btn.classList.add("active");
      activeStatus = btn.dataset.status;
      renderLinks();
    });
  });

  /* Bulk selection */
  selectAll.addEventListener("change", () => {
    const filtered = getFilteredLinks();
    if (selectAll.checked) {
      filtered.forEach((l) => selectedSlugs.add(l.slug));
    } else {
      filtered.forEach((l) => selectedSlugs.delete(l.slug));
    }
    renderLinks();
  });

  $("bulk-clear-btn").addEventListener("click", () => {
    selectedSlugs.clear();
    renderLinks();
  });

  $("bulk-pause-btn").addEventListener("click", async () => {
    for (const slug of selectedSlugs) {
      await fetch(`/api/links/${encodeURIComponent(slug)}`, {
        method: "PATCH",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ paused: true }),
      });
    }
    toast(`Paused ${selectedSlugs.size} link(s)`);
    selectedSlugs.clear();
    await loadLinks();
  });

  $("bulk-resume-btn").addEventListener("click", async () => {
    for (const slug of selectedSlugs) {
      await fetch(`/api/links/${encodeURIComponent(slug)}`, {
        method: "PATCH",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ paused: false }),
      });
    }
    toast(`Resumed ${selectedSlugs.size} link(s)`);
    selectedSlugs.clear();
    await loadLinks();
  });

  $("bulk-delete-btn").addEventListener("click", async () => {
    for (const slug of selectedSlugs) {
      await fetch(`/api/links/${encodeURIComponent(slug)}`, { method: "DELETE" });
    }
    toast(`Deleted ${selectedSlugs.size} link(s)`);
    selectedSlugs.clear();
    await loadLinks();
  });

  /* =====================================================================
   * Modals: QR Code & Edit
   * ===================================================================== */
  function openQrModal(url, slug) {
    qrState.url = url;
    qrState.slug = slug;
    $("qr-url-label").textContent = url;
    renderQr();
    $("qr-modal").classList.remove("hidden");
  }

  function renderQr() {
    const svg = QR.toSvgString(qrState.url, qrState.color);
    $("qr-canvas-box").innerHTML = svg || "<p class='muted small'>URL too long for compact QR.</p>";
  }

  document.querySelectorAll("#qr-modal .swatch").forEach((sw) => {
    sw.addEventListener("click", () => {
      document.querySelectorAll("#qr-modal .swatch").forEach((s) => s.classList.remove("active"));
      sw.classList.add("active");
      qrState.color = sw.dataset.color;
      renderQr();
    });
  });

  $("qr-dl-svg").addEventListener("click", () => {
    const svg = QR.toSvgString(qrState.url, qrState.color);
    if (!svg) return;
    const blob = new Blob([svg], { type: "image/svg+xml" });
    const a = document.createElement("a");
    a.href = URL.createObjectURL(blob);
    a.download = `snipc-${qrState.slug}.svg`;
    a.click();
    URL.revokeObjectURL(a.href);
    toast("Downloaded QR SVG");
  });

  $("qr-dl-png").addEventListener("click", () => {
    const svg = QR.toSvgString(qrState.url, qrState.color);
    if (!svg) return;
    const img = new Image();
    img.onload = () => {
      const canvas = document.createElement("canvas");
      canvas.width = 512;
      canvas.height = 512;
      const ctx = canvas.getContext("2d");
      ctx.fillStyle = "#ffffff";
      ctx.fillRect(0, 0, 512, 512);
      ctx.drawImage(img, 0, 0, 512, 512);
      const a = document.createElement("a");
      a.href = canvas.toDataURL("image/png");
      a.download = `snipc-${qrState.slug}.png`;
      a.click();
      toast("Downloaded QR PNG");
    };
    img.src = "data:image/svg+xml;charset=utf-8," + encodeURIComponent(svg);
  });

  function openEditModal(item) {
    $("edit-slug").value = item.slug;
    $("edit-slug-display").value = `${window.location.host}/${item.slug}`;
    $("edit-url").value = item.target_url;
    $("edit-title-input").value = item.title || "";
    $("edit-tag-input").value = item.tag || "";
    $("edit-maxclicks").value = item.max_clicks || 0;
    $("edit-expires").value = "keep";
    $("edit-paused").checked = !!item.paused;
    $("edit-modal").classList.remove("hidden");
  }

  $("edit-form").addEventListener("submit", async (e) => {
    e.preventDefault();
    const slug = $("edit-slug").value;
    const body = {
      url: $("edit-url").value.trim(),
      title: $("edit-title-input").value.trim(),
      tag: $("edit-tag-input").value.trim(),
      max_clicks: parseInt($("edit-maxclicks").value, 10) || 0,
      paused: $("edit-paused").checked,
    };
    const exp = $("edit-expires").value;
    if (exp !== "keep") body.expires_days = parseInt(exp, 10) || 0;

    try {
      const res = await fetch(`/api/links/${encodeURIComponent(slug)}`, {
        method: "PATCH",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify(body),
      });
      if (!res.ok) {
        const d = await res.json();
        toast(d.error || "Could not save changes");
        return;
      }
      $("edit-modal").classList.add("hidden");
      toast(`Saved changes to /${slug}`);
      await loadLinks();
    } catch {
      toast("Network error while saving");
    }
  });

  document.querySelectorAll("[data-close]").forEach((btn) => {
    btn.addEventListener("click", () => $(btn.dataset.close).classList.add("hidden"));
  });

  document.querySelectorAll(".modal-backdrop").forEach((bd) => {
    bd.addEventListener("click", (e) => {
      if (e.target === bd) bd.classList.add("hidden");
    });
  });

  /* =====================================================================
   * QR Studio (Link -> QR) & QR Scanner (QR -> Link)
   * ===================================================================== */
  const studioState = { color: "#09090b" };
  let qrCamStream = null;
  let qrScanTimer = null;

  function downloadSvg(svg, filename) {
    if (!svg) return;
    const blob = new Blob([svg], { type: "image/svg+xml" });
    const a = document.createElement("a");
    a.href = URL.createObjectURL(blob);
    a.download = filename;
    a.click();
    URL.revokeObjectURL(a.href);
    toast(`Downloaded ${filename}`);
  }

  function downloadPng(svg, filename, size = 1024) {
    if (!svg) return;
    const img = new Image();
    img.onload = () => {
      const aspect = img.naturalHeight && img.naturalWidth ? img.naturalHeight / img.naturalWidth : 1;
      const canvas = document.createElement("canvas");
      canvas.width = size;
      canvas.height = Math.round(size * aspect);
      const ctx = canvas.getContext("2d");
      ctx.fillStyle = "#ffffff";
      ctx.fillRect(0, 0, canvas.width, canvas.height);
      ctx.drawImage(img, 0, 0, canvas.width, canvas.height);
      const a = document.createElement("a");
      a.href = canvas.toDataURL("image/png");
      a.download = filename;
      a.click();
      toast(`Downloaded ${filename}`);
    };
    img.src = "data:image/svg+xml;charset=utf-8," + encodeURIComponent(svg);
  }

  function getStudioSvg() {
    const val = $("qr-gen-input").value.trim();
    if (!val) return "";
    return QR.toSvgString(val, studioState.color, {
      round: $("qr-gen-round").checked,
      frame: $("qr-gen-frame").checked,
    });
  }

  function renderStudioQr() {
    const val = $("qr-gen-input").value.trim();
    const box = $("qr-studio-canvas");
    const lbl = $("qr-studio-label");
    if (!val) {
      box.innerHTML = "";
      lbl.textContent = "Enter a URL above to generate";
      return;
    }
    const svg = getStudioSvg();
    box.innerHTML = svg || "<p class='muted small'>Text too long for compact QR (max ~100 chars).</p>";
    lbl.textContent = val;
  }

  $("qr-gen-input").addEventListener("input", renderStudioQr);
  $("qr-gen-round").addEventListener("change", renderStudioQr);
  $("qr-gen-frame").addEventListener("change", renderStudioQr);
  document.querySelectorAll("[data-studio-color]").forEach((sw) => {
    sw.addEventListener("click", () => {
      document.querySelectorAll("[data-studio-color]").forEach((s) => s.classList.remove("active"));
      sw.classList.add("active");
      studioState.color = sw.dataset.studioColor;
      renderStudioQr();
    });
  });
  $("qr-studio-svg").addEventListener("click", () => downloadSvg(getStudioSvg(), "snipc-qr.svg"));
  $("qr-studio-png").addEventListener("click", () => downloadPng(getStudioSvg(), "snipc-qr.png", 1024));

  function showDecodedQr(text) {
    const msg = $("qr-scan-msg");
    msg.classList.add("hidden");
    const res = $("qr-scan-result");
    $("qr-scan-text").textContent = text;
    const isUrl = /^https?:\/\//i.test(text);
    const openEl = $("qr-scan-open");
    openEl.classList.toggle("hidden", !isUrl);
    if (isUrl) openEl.href = text;
    $("qr-scan-shorten").classList.toggle("hidden", !isUrl);
    res.classList.remove("hidden");
    toast("QR code decoded");
  }

  function showScanError(text) {
    const msg = $("qr-scan-msg");
    msg.textContent = text;
    msg.classList.remove("hidden");
  }

  async function decodeImageSource(source) {
    if (!("BarcodeDetector" in window)) {
      showScanError("QR scanning requires Chrome, Edge, or Android with BarcodeDetector support.");
      return;
    }
    try {
      const detector = new BarcodeDetector({ formats: ["qr_code"] });
      const results = await detector.detect(source);
      if (results && results.length > 0 && results[0].rawValue) {
        showDecodedQr(results[0].rawValue);
      } else {
        showScanError("No QR code found in this image. Try a clearer crop.");
      }
    } catch {
      showScanError("Could not decode QR code from this image.");
    }
  }

  async function handleQrFile(file) {
    if (!file || !file.type.startsWith("image/")) {
      showScanError("Please select a valid image file (PNG, JPG, WebP).");
      return;
    }
    try {
      const bitmap = await createImageBitmap(file);
      await decodeImageSource(bitmap);
      if (bitmap.close) bitmap.close();
    } catch {
      showScanError("Failed to read the selected image.");
    }
  }

  const dropzone = $("qr-dropzone");
  const fileInput = $("qr-file-input");
  $("qr-pick-btn").addEventListener("click", (e) => { e.stopPropagation(); fileInput.click(); });
  dropzone.addEventListener("click", () => fileInput.click());
  fileInput.addEventListener("change", () => {
    if (fileInput.files && fileInput.files[0]) handleQrFile(fileInput.files[0]);
  });
  dropzone.addEventListener("dragover", (e) => { e.preventDefault(); dropzone.classList.add("dragover"); });
  dropzone.addEventListener("dragleave", () => dropzone.classList.remove("dragover"));
  dropzone.addEventListener("drop", (e) => {
    e.preventDefault();
    dropzone.classList.remove("dragover");
    if (e.dataTransfer.files && e.dataTransfer.files[0]) handleQrFile(e.dataTransfer.files[0]);
  });

  document.addEventListener("paste", (e) => {
    if (views.qr.classList.contains("hidden")) return;
    const items = e.clipboardData && e.clipboardData.items;
    if (!items) return;
    for (const item of items) {
      if (item.type.startsWith("image/")) {
        handleQrFile(item.getAsFile());
        break;
      }
    }
  });

  function stopQrCamera() {
    if (qrScanTimer) { clearInterval(qrScanTimer); qrScanTimer = null; }
    if (qrCamStream) {
      qrCamStream.getTracks().forEach((t) => t.stop());
      qrCamStream = null;
    }
    $("qr-video").classList.add("hidden");
    $("qr-cam-btn").textContent = "Scan with camera";
  }

  $("qr-cam-btn").addEventListener("click", async () => {
    if (qrCamStream) { stopQrCamera(); return; }
    if (!("BarcodeDetector" in window) || !navigator.mediaDevices) {
      showScanError("Camera QR scanning requires a supported browser (Chrome/Edge/Android) over HTTPS.");
      return;
    }
    try {
      $("qr-scan-msg").classList.add("hidden");
      qrCamStream = await navigator.mediaDevices.getUserMedia({ video: { facingMode: "environment" } });
      const video = $("qr-video");
      video.srcObject = qrCamStream;
      await video.play();
      video.classList.remove("hidden");
      $("qr-cam-btn").textContent = "Stop camera";
      const detector = new BarcodeDetector({ formats: ["qr_code"] });
      qrScanTimer = setInterval(async () => {
        try {
          const found = await detector.detect(video);
          if (found && found.length > 0 && found[0].rawValue) {
            stopQrCamera();
            showDecodedQr(found[0].rawValue);
          }
        } catch {}
      }, 350);
    } catch {
      showScanError("Camera access was denied or unavailable.");
      stopQrCamera();
    }
  });

  $("qr-scan-copy").addEventListener("click", () =>
    copyText($("qr-scan-text").textContent, "Copied decoded QR content")
  );
  $("qr-scan-shorten").addEventListener("click", () => {
    const val = $("qr-scan-text").textContent.trim();
    if (!val) return;
    switchView("links");
    urlInput.value = val;
    urlInput.focus();
    toast("Ready to shorten decoded link");
  });

  /* Keyboard shortcuts */
  document.addEventListener("keydown", (e) => {
    if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "k") {
      e.preventDefault();
      filterInput.focus();
    } else if (e.key === "Escape") {
      $("qr-modal").classList.add("hidden");
      $("edit-modal").classList.add("hidden");
    }
  });

  loadLinks();
})();
