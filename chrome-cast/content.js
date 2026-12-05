// PopkaTV Chrome Extension: добавляет кнопку «На pipa» к HTML5/YouTube видео и синхронизирует таймлайн
// с локальным хостом PopkaLink (http://127.0.0.1:47205).
(() => {
  const API = 'http://127.0.0.1:47205';
  let casting = false;
  let activeVideo = null;
  let syncTimer = null;

  async function post(path, payload) {
    try {
      if (typeof chrome !== 'undefined' && chrome.runtime && chrome.runtime.sendMessage) {
        const res = await chrome.runtime.sendMessage({ type: 'popkatv_post', path, payload: payload || {} });
        return Boolean(res && res.ok);
      }
      const res = await fetch(API + path, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json', 'X-PopkaCast-Source': 'popkatv' },
        body: JSON.stringify(payload || {}),
      });
      return res.ok;
    } catch {
      return false;
    }
  }

  function detachListeners() {
    if (!activeVideo) return;
    activeVideo.removeEventListener('play', syncNow);
    activeVideo.removeEventListener('pause', syncNow);
    activeVideo.removeEventListener('seeked', syncNow);
    activeVideo.removeEventListener('ratechange', syncNow);
    activeVideo = null;
  }

  function stopCastUi(btn) {
    casting = false;
    clearInterval(syncTimer);
    syncTimer = null;
    detachListeners();
    if (btn) {
      btn.textContent = 'На pipa';
      btn.style.background = '#182642';
      btn.style.color = '#F3F6FF';
    }
  }

  function mediaUrlFor(video) {
    if (video.currentSrc && /^https?:\/\//.test(video.currentSrc)) return video.currentSrc;
    const srcEl = video.querySelector('source[src^="http"]');
    if (srcEl) return srcEl.src;
    return location.href;
  }

  function syncNow() {
    if (!casting || !activeVideo) return;
    post('/timeline', {
      mediaUs: Math.round((activeVideo.currentTime || 0) * 1e6),
      rateMilli: activeVideo.paused ? 0 : Math.round((activeVideo.playbackRate || 1) * 1000),
    });
  }

  async function toggleCast(btn) {
    const video = document.querySelector('video');
    if (casting) {
      stopCastUi(btn);
      await post('/stop', {});
      return;
    }
    if (!video) return;
    const url = mediaUrlFor(video);
    const ok = await post('/cast', {
      url,
      mediaUs: Math.round((video.currentTime || 0) * 1e6),
      rateMilli: video.paused ? 0 : Math.round((video.playbackRate || 1) * 1000),
      localAudio: false,
    });
    if (!ok) {
      btn.textContent = 'Нет хоста';
      setTimeout(() => { btn.textContent = 'На pipa'; }, 1800);
      return;
    }
    detachListeners();
    casting = true;
    activeVideo = video;
    btn.textContent = 'На pipa ●';
    btn.style.background = '#B7A7FF';
    btn.style.color = '#181334';
    video.addEventListener('play', syncNow);
    video.addEventListener('pause', syncNow);
    video.addEventListener('seeked', syncNow);
    video.addEventListener('ratechange', syncNow);
    syncTimer = setInterval(syncNow, 1500);
  }

  function attachButton() {
    const ytControls = document.querySelector('.ytp-right-controls');
    if (!ytControls || document.getElementById('popkatv-btn')) return;

    const btn = document.createElement('button');
    btn.id = 'popkatv-btn';
    btn.className = 'ytp-button';
    btn.title = 'Воспроизвести напрямую на Xiaomi Pad 6 (PopkaLink)';
    btn.textContent = 'На pipa';
    Object.assign(btn.style, {
      width: 'auto',
      padding: '0 10px',
      marginRight: '6px',
      borderRadius: '10px',
      background: '#182642',
      color: '#F3F6FF',
      fontWeight: '600',
      fontSize: '12px',
      lineHeight: '28px',
      height: '28px',
      alignSelf: 'center',
      border: '1px solid #536784',
      cursor: 'pointer',
    });
    btn.addEventListener('click', (e) => {
      e.stopPropagation();
      toggleCast(btn);
    });
    ytControls.prepend(btn);
  }

  window.addEventListener('yt-navigate-finish', () => {
    if (casting) {
      stopCastUi(document.getElementById('popkatv-btn'));
      post('/stop', {});
    }
    attachButton();
  });
  new MutationObserver(attachButton).observe(document.body || document.documentElement, { childList: true, subtree: true });
  attachButton();
})();
