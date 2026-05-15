const API_KEY = "YOUR_API_KEY_HERE";

let isHeating = false;

// Polling for ESP32 status
setInterval(fetchStatus, 2000);

async function fetchStatus() {
    try {
        const response = await fetch('/status');
        const data = await response.json();

        // Update temperature text
        document.getElementById('currentTemp').innerText = data.temp;

        // Update state text
        const stateEl = document.getElementById('kettleState');
        const dotEl = document.getElementById('statusDot');
        stateEl.innerText = data.state;

        // Check if heating based on exact state string from ESP32
        const stateStr = data.state;
        if (stateStr === "ISITILIYOR" || stateStr === "ISITIYOR" || stateStr.toLowerCase().includes("heating")) {
            setHeatingState("heating", data.temp);
        } else if (stateStr === "SICAK TUTULUYOR") {
            setHeatingState("keeping-warm", data.temp);
        } else {
            setHeatingState("idle", data.temp);
        }

    } catch (e) {
        console.log("ESP32'ye ulaşılamıyor.");
        document.getElementById('kettleState').innerText = "Bağlantı Koptu";
        document.getElementById('statusDot').className = "status-dot";
    }
}

// Visual updates for heating
function setHeatingState(state, currentTemp) {
    const ring = document.getElementById('heatRing');
    const dot = document.getElementById('statusDot');
    const waterFill = document.getElementById('waterFill');

    // Reset classes
    ring.classList.remove('heating', 'keeping-warm');
    dot.className = "status-dot";

    let tempVal = parseFloat(currentTemp) || 20;
    let percentage = ((tempVal - 20) / 80) * 100;
    if (percentage < 0) percentage = 0;
    if (percentage > 100) percentage = 100;

    const stopBtn = document.getElementById('stopBtn');

    if (state === "heating") {
        ring.classList.add('heating');
        dot.classList.add('heating');
        waterFill.style.height = `${percentage}%`;
        stopBtn.style.display = "flex";
    } else if (state === "keeping-warm") {
        ring.classList.add('keeping-warm');
        dot.classList.add('keeping-warm');
        waterFill.style.height = `${percentage}%`;
        stopBtn.style.display = "flex";
    } else {
        dot.classList.add('active');
        waterFill.style.height = "0%";
        stopBtn.style.display = "none";
    }
}

// Tabs Logic
function switchTab(tabId) {
    document.querySelectorAll('.tab-content').forEach(tab => tab.classList.remove('active'));
    document.querySelectorAll('.tab-btn').forEach(btn => btn.classList.remove('active'));

    document.getElementById(tabId + 'Tab').classList.add('active');
    event.target.classList.add('active');

    // Hide AI heat button when switching tabs
    document.getElementById('heatBtn').style.display = "none";
}

// Slider Logic
function updateSliderValue() {
    const val = document.getElementById('tempSlider').value;
    document.getElementById('manualTargetValue').innerText = val;
}

// AI Logic
async function askAI() {
    const input = document.getElementById('userInput').value;
    const responseBox = document.getElementById('aiResponse');
    const heatBtn = document.getElementById('heatBtn');
    const aiBtn = document.getElementById('aiBtn');

    if (!input) {
        showToast("Lütfen ne demleyeceğinizi yazın", "error");
        return;
    }

    aiBtn.innerHTML = '<span class="btn-text">Düşünüyor...</span>';
    responseBox.innerText = "";
    heatBtn.style.display = "none";

    const prompt = `Kullanıcı '${input}' hazırlamak istiyor. Bunun için ideal su ya da belirtildiyse süt sıcaklığını SADECE İKİ HANELİ BİR RAKAM olarak ver. Başka hiçbir harf veya sembol kullanma. Eğer bu bir içecek veya yiyecek değilse ya da anlamsız bir girişse, SADECE 0 yaz.`;

    try {
        let retries = 2;
        let data = null;

        while (retries >= 0) {
            const response = await fetch(`https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-flash:generateContent?key=${API_KEY}`, {
                method: "POST",
                headers: { "Content-Type": "application/json" },
                body: JSON.stringify({ contents: [{ parts: [{ text: prompt }] }] })
            });

            if (response.ok) {
                data = await response.json();
                break; // Başarılı olursa döngüden çık
            }

            if (retries === 0) throw new Error(`API Hatası: ${response.status}`);
            retries--;
            // Hata alırsak 1 saniye bekleyip tekrar deniyoruz (özellikle 503 ve 429 hataları için)
            await new Promise(r => setTimeout(r, 1000));
        }

        const targetTemp = data.candidates[0].content.parts[0].text.trim();

        // AI geçersiz giriş için 0 döndürürse hata göster
        if (targetTemp === "0" || targetTemp === "00") {
            responseBox.innerText = "Geçersiz giriş. Lütfen bir içecek veya yiyecek adı yazın.";
            showToast("Hatalı giriş: Geçerli bir içecek/yiyecek yazın", "error");
            return;
        }

        responseBox.innerHTML = `<strong>${input}</strong> için ideal sıcaklık önerisi.`;
        document.getElementById('targetValue').innerText = targetTemp;
        heatBtn.style.display = "flex";

        showToast("Yapay zeka önerisi alındı", "success");

    } catch (error) {
        console.error(error);
        responseBox.innerText = "Yapay zeka servisi şu an yoğun.";
        showToast("Servis yoğun, lütfen tekrar deneyin.", "error");
    } finally {
        aiBtn.innerHTML = '<span class="btn-text">Tekrar Sor</span>';
    }
}

// Send target to ESP (AI)
function sendAITargetToESP() {
    const target = document.getElementById('targetValue').innerText;
    executeHeatCommand(target);
    document.getElementById('heatBtn').style.display = "none";
    document.getElementById('userInput').value = "";
    document.getElementById('aiResponse').innerText = "";
}

// Send target to ESP (Manual)
function sendManualTarget() {
    const target = document.getElementById('tempSlider').value;
    executeHeatCommand(target);
}

// Shared Heat Execution
function executeHeatCommand(targetTemp) {
    const keepWarm = document.getElementById('keepWarmSwitch').checked;

    // Send request to ESP32
    fetch(`/set_target?temp=${targetTemp}&keepWarm=${keepWarm}`)
        .then(async response => {
            if (response.status === 400) {
                const body = await response.text();
                if (body === "HEDEF_DUSUK") {
                    showToast("Hedef sıcaklık mevcut sıcaklıktan düşük! Isıtma başlatılamadı.", "error");
                } else {
                    showToast("Geçersiz istek.", "error");
                }
                return;
            }
            if (!response.ok) throw new Error("Ağ hatası");

            const kwMsg = keepWarm ? " (10 Dk Sıcak Tutulacak)" : "";
            showToast(`Hedef ${targetTemp}°C olarak ayarlandı. Isıtılıyor${kwMsg}`, "success");

            // Optimistically set UI to heating state
            setHeatingState("heating", document.getElementById('currentTemp').innerText);
            isHeating = true;
        })
        .catch(err => {
            console.error(err);
            showToast(`Kettle'a ulaşılamıyor (Bağlantı Yok)`, "error");
            // Set UI back to normal since it failed
            setHeatingState("idle", document.getElementById('currentTemp').innerText);
        });
}

// Stop Heating Execution
function stopHeating() {
    fetch('/stop')
        .then(response => {
            if (!response.ok) throw new Error("Ağ hatası");
            showToast("Isıtma başarıyla durduruldu", "info");
            setHeatingState("idle", document.getElementById('currentTemp').innerText);
            isHeating = false;
        })
        .catch(err => {
            console.error(err);
            showToast("Bağlantı hatası: Durdurulamadı", "error");
        });
}

// Custom Toast Notification System
function showToast(message, type = "info") {
    const container = document.getElementById('toastContainer');
    const toast = document.createElement('div');
    toast.className = 'toast';

    // Icon based on type (Professional SVGs)
    let icon = `<svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="#3b82f6" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="10"></circle><line x1="12" y1="16" x2="12" y2="12"></line><line x1="12" y1="8" x2="12.01" y2="8"></line></svg>`; // info

    if (type === "success") {
        // Cleaner, simple checkmark
        icon = `<svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="#10b981" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"><polyline points="20 6 9 17 4 12"></polyline></svg>`;
    }
    if (type === "error") {
        icon = `<svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="#ef4444" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round"><path d="M10.29 3.86L1.82 18a2 2 0 0 0 1.71 3h16.94a2 2 0 0 0 1.71-3L13.71 3.86a2 2 0 0 0-3.42 0z"></path><line x1="12" y1="9" x2="12" y2="13"></line><line x1="12" y1="17" x2="12.01" y2="17"></line></svg>`;
    }

    toast.innerHTML = `<span style="display: flex; align-items: center;">${icon}</span> <span>${message}</span>`;
    container.appendChild(toast);

    // Remove after 3 seconds
    setTimeout(() => {
        toast.classList.add('hiding');
        setTimeout(() => toast.remove(), 300);
    }, 3000);
}