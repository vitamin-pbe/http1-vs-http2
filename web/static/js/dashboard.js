const modeNames = {
    serial: 'HTTP/1.1 串行',
    pipelining: 'HTTP/1.1 管道化',
    multiplex: 'HTTP/2 多路复用'
};

const modeColors = {
    serial: '#4C78A8',
    pipelining: '#F58518',
    multiplex: '#54A24B'
};

let latestResults = {};
let currentMode = null;

const durationChart = echarts.init(document.getElementById('durationChart'));
const holChart = echarts.init(document.getElementById('holChart'));
const timelineChart = echarts.init(document.getElementById('timelineChart'));

function showMessage(text, type = 'info') {
    const el = document.getElementById('message');
    el.className = `alert alert-${type} mt-3`;
    el.textContent = text;
    el.classList.remove('d-none');
}

function clearMessage() {
    document.getElementById('message').classList.add('d-none');
}

function setBusy(isBusy) {
    document.getElementById('runSingleBtn').disabled = isBusy;
    document.getElementById('runAllBtn').disabled = isBusy;
    document.getElementById('startServerBtn').disabled = isBusy;
    document.getElementById('stopServerBtn').disabled = isBusy;
}

function getConfig() {
    return {
        mode: document.getElementById('mode').value,
        requests: Number(document.getElementById('requests').value),
        delay: Number(document.getElementById('delay').value),
        loss: Number(document.getElementById('loss').value),
        timeout: Number(document.getElementById('timeout').value),
        host: document.getElementById('host').value || '127.0.0.1',
        port: Number(document.getElementById('port').value)
    };
}

async function postJson(url, data = {}) {
    const response = await fetch(url, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(data)
    });
    const payload = await response.json();
    if (!response.ok) {
        throw new Error(payload.message || payload.error || '请求失败');
    }
    return payload;
}

async function refreshServerStatus() {
    const response = await fetch('/api/server/status');
    const data = await response.json();
    const el = document.getElementById('serverStatus');
    if (data.running) {
        el.textContent = `服务器运行中 PID ${data.pid}`;
        el.className = 'status-pill status-on';
    } else {
        el.textContent = '服务器未运行';
        el.className = 'status-pill status-off';
    }
}

function updateSummary(result) {
    if (!result) {
        document.getElementById('metricDuration').textContent = '--';
        document.getElementById('metricCompleted').textContent = '--';
        document.getElementById('metricFailed').textContent = '--';
        document.getElementById('metricHol').textContent = '--';
        return;
    }
    const s = result.summary;
    document.getElementById('metricDuration').textContent = `${s.total_duration_ms.toFixed(1)} ms`;
    document.getElementById('metricCompleted').textContent = `${s.completed_requests}/${s.total_requests}`;
    document.getElementById('metricFailed').textContent = String(s.failed_requests);
    document.getElementById('metricHol').textContent = String(s.hol_block_count);
}

function renderComparison(results) {
    const modes = Object.keys(results).filter(mode => results[mode] && results[mode].summary);
    const labels = modes.map(mode => modeNames[mode]);
    const durations = modes.map(mode => results[mode].summary.total_duration_ms);
    const holCounts = modes.map(mode => results[mode].summary.hol_block_count);
    const colors = modes.map(mode => modeColors[mode]);

    durationChart.setOption({
        tooltip: { trigger: 'axis' },
        grid: { left: 55, right: 25, top: 35, bottom: 60 },
        xAxis: { type: 'category', data: labels, axisLabel: { interval: 0, rotate: 15 } },
        yAxis: { type: 'value', name: 'ms' },
        series: [{
            name: '总耗时',
            type: 'bar',
            data: durations.map((value, index) => ({ value, itemStyle: { color: colors[index] } })),
            label: { show: true, position: 'top', formatter: '{c} ms' },
            barWidth: 42
        }]
    });

    holChart.setOption({
        tooltip: { trigger: 'axis' },
        grid: { left: 55, right: 25, top: 35, bottom: 60 },
        xAxis: { type: 'category', data: labels, axisLabel: { interval: 0, rotate: 15 } },
        yAxis: { type: 'value', name: '次数', minInterval: 1 },
        series: [{
            name: 'HOL 次数',
            type: 'bar',
            data: holCounts.map((value, index) => ({ value, itemStyle: { color: colors[index] } })),
            label: { show: true, position: 'top' },
            barWidth: 42
        }]
    });
}

function renderTimeline(result) {
    if (!result || !result.requests) {
        timelineChart.clear();
        return;
    }
    const requests = result.requests;
    const yLabels = requests.map(req => `请求 ${req.id}`);
    const waitData = requests.map((req, index) => {
        const t = req.timeline;
        return [t.send_ms, t.first_byte_ms, index, req.hol_blocked, req.hol_block_duration_ms];
    });
    const transferData = requests.map((req, index) => {
        const t = req.timeline;
        return [t.first_byte_ms, t.complete_ms, index, req.hol_blocked, req.hol_block_duration_ms];
    });

    function renderItem(color) {
        return function(params, api) {
            const start = api.coord([api.value(0), api.value(2)]);
            const end = api.coord([api.value(1), api.value(2)]);
            const height = Math.max(8, api.size([0, 1])[1] * 0.45);
            return {
                type: 'rect',
                shape: {
                    x: start[0],
                    y: start[1] - height / 2,
                    width: Math.max(1, end[0] - start[0]),
                    height: height
                },
                style: api.style({ fill: color })
            };
        };
    }

    timelineChart.setOption({
        tooltip: {
            formatter: function(params) {
                const start = params.value[0];
                const end = params.value[1];
                const req = requests[params.value[2]];
                return `请求 ${req.id}<br/>阶段：${params.seriesName}<br/>开始：${start.toFixed(2)} ms<br/>结束：${end.toFixed(2)} ms<br/>耗时：${(end - start).toFixed(2)} ms`;
            }
        },
        legend: { data: ['等待首字节', '响应体传输'], top: 5 },
        grid: { left: 80, right: 35, top: 50, bottom: 45 },
        xAxis: { type: 'value', name: '时间(ms)' },
        yAxis: { type: 'category', data: yLabels },
        series: [
            { name: '等待首字节', type: 'custom', renderItem: renderItem('#F2B84B'), encode: { x: [0, 1], y: 2 }, data: waitData },
            { name: '响应体传输', type: 'custom', renderItem: renderItem('#59C98D'), encode: { x: [0, 1], y: 2 }, data: transferData }
        ]
    });
}

function renderTable(result) {
    const tbody = document.getElementById('requestTableBody');
    tbody.innerHTML = '';
    if (!result || !result.requests || result.requests.length === 0) {
        tbody.innerHTML = '<tr><td colspan="9" class="text-center text-muted">暂无数据</td></tr>';
        return;
    }
    result.requests.forEach(req => {
        const t = req.timeline;
        const cls = req.state === 'completed' ? 'badge-completed' : (req.state === 'failed' ? 'badge-failed' : 'badge-waiting');
        const tr = document.createElement('tr');
        tr.innerHTML = `
            <td>${req.id}</td>
            <td>${currentMode ? modeNames[currentMode] : '-'}</td>
            <td>${req.url || '-'}</td>
            <td><span class="badge-state ${cls}">${req.state}</span></td>
            <td>${t.send_ms.toFixed(2)}</td>
            <td>${t.first_byte_ms.toFixed(2)}</td>
            <td>${t.complete_ms.toFixed(2)}</td>
            <td>${t.waiting_duration_ms.toFixed(2)}</td>
            <td>${req.hol_block_duration_ms.toFixed(2)}</td>
        `;
        tbody.appendChild(tr);
    });
}

function renderTimelineCombined(results) {
    const entries = [];
    Object.keys(results).forEach(mode => {
        const result = results[mode];
        if (!result || !result.requests) {
            return;
        }
        result.requests.forEach(req => {
            entries.push({ mode, req });
        });
    });

    if (entries.length === 0) {
        timelineChart.clear();
        return;
    }

    const yLabels = entries.map(item => `${modeNames[item.mode]} #${item.req.id}`);
    const waitData = entries.map((item, index) => {
        const t = item.req.timeline;
        const end = t.first_byte_ms || t.send_ms;
        return [t.send_ms, end, index];
    });
    const transferData = entries.map((item, index) => {
        const t = item.req.timeline;
        const start = t.first_byte_ms || t.send_ms;
        const end = t.complete_ms || start;
        return [start, end, index];
    });

    function renderItem(color) {
        return function(params, api) {
            const start = api.coord([api.value(0), api.value(2)]);
            const end = api.coord([api.value(1), api.value(2)]);
            const height = Math.max(6, api.size([0, 1])[1] * 0.42);
            return {
                type: 'rect',
                shape: {
                    x: start[0],
                    y: start[1] - height / 2,
                    width: Math.max(1, end[0] - start[0]),
                    height: height
                },
                style: api.style({ fill: color })
            };
        };
    }

    timelineChart.setOption({
        tooltip: {
            formatter: function(params) {
                const start = params.value[0];
                const end = params.value[1];
                const item = entries[params.value[2]];
                return `${modeNames[item.mode]} 请求 ${item.req.id}<br/>阶段：${params.seriesName}<br/>状态：${item.req.state}<br/>开始：${start.toFixed(2)} ms<br/>结束：${end.toFixed(2)} ms<br/>耗时：${(end - start).toFixed(2)} ms`;
            }
        },
        legend: { data: ['等待首字节', '响应体传输'], top: 5 },
        grid: { left: 160, right: 35, top: 50, bottom: 45 },
        xAxis: { type: 'value', name: '时间(ms)' },
        yAxis: { type: 'category', data: yLabels },
        series: [
            { name: '等待首字节', type: 'custom', renderItem: renderItem('#F2B84B'), encode: { x: [0, 1], y: 2 }, data: waitData },
            { name: '响应体传输', type: 'custom', renderItem: renderItem('#59C98D'), encode: { x: [0, 1], y: 2 }, data: transferData }
        ]
    });
}

function renderTableCombined(results) {
    const tbody = document.getElementById('requestTableBody');
    tbody.innerHTML = '';
    const modes = Object.keys(results).filter(mode => results[mode] && results[mode].requests);

    if (modes.length === 0) {
        tbody.innerHTML = '<tr><td colspan="9" class="text-center text-muted">暂无数据</td></tr>';
        return;
    }

    modes.forEach(mode => {
        results[mode].requests.forEach(req => {
            const t = req.timeline;
            const cls = req.state === 'completed' ? 'badge-completed' : (req.state === 'failed' ? 'badge-failed' : 'badge-waiting');
            const tr = document.createElement('tr');
            tr.innerHTML = `
                <td>${req.id}</td>
                <td>${modeNames[mode]}</td>
                <td>${req.url || '-'}</td>
                <td><span class="badge-state ${cls}">${req.state}</span></td>
                <td>${t.send_ms.toFixed(2)}</td>
                <td>${t.first_byte_ms.toFixed(2)}</td>
                <td>${t.complete_ms.toFixed(2)}</td>
                <td>${t.waiting_duration_ms.toFixed(2)}</td>
                <td>${req.hol_block_duration_ms.toFixed(2)}</td>
            `;
            tbody.appendChild(tr);
        });
    });
}

function showResult(mode, result) {
    currentMode = mode;
    latestResults[mode] = result;
    updateSummary(result);
    renderComparison(latestResults);
    renderTimeline(result);
    renderTable(result);
    const link = document.getElementById('downloadLink');
    link.href = `/download/${mode}.json`;
    link.classList.remove('d-none');
}

async function startServer() {
    clearMessage();
    setBusy(true);
    try {
        const data = await postJson('/api/server/start');
        showMessage(data.message, 'success');
        await refreshServerStatus();
    } catch (err) {
        showMessage(err.message, 'danger');
    } finally {
        setBusy(false);
    }
}

async function stopServer() {
    clearMessage();
    setBusy(true);
    try {
        const data = await postJson('/api/server/stop');
        showMessage(data.message, 'success');
        await refreshServerStatus();
    } catch (err) {
        showMessage(err.message, 'danger');
    } finally {
        setBusy(false);
    }
}

async function runSingle() {
    clearMessage();
    setBusy(true);
    try {
        const config = getConfig();
        showMessage('实验运行中，请稍候...', 'info');
        const data = await postJson('/api/run', config);
        showResult(config.mode, data.result);
        showMessage(`${modeNames[config.mode]} 实验完成`, 'success');
    } catch (err) {
        showMessage(err.message, 'danger');
    } finally {
        setBusy(false);
    }
}

async function runAll() {
    clearMessage();
    setBusy(true);
    try {
        const config = getConfig();
        showMessage('三模式对比实验运行中，请稍候...', 'info');
        const data = await postJson('/api/run-all', config);
        latestResults = {};
        Object.keys(data.results).forEach(mode => {
            if (data.results[mode].success) {
                latestResults[mode] = data.results[mode].result;
            }
        });
        renderComparison(latestResults);
        renderTimelineCombined(latestResults);
        renderTableCombined(latestResults);
        updateSummary({
            summary: {
                total_duration_ms: Object.values(latestResults).reduce((max, result) => Math.max(max, result.summary.total_duration_ms), 0),
                completed_requests: Object.values(latestResults).reduce((sum, result) => sum + result.summary.completed_requests, 0),
                total_requests: Object.values(latestResults).reduce((sum, result) => sum + result.summary.total_requests, 0),
                failed_requests: Object.values(latestResults).reduce((sum, result) => sum + result.summary.failed_requests, 0),
                hol_block_count: Object.values(latestResults).reduce((sum, result) => sum + result.summary.hol_block_count, 0)
            }
        });
        currentMode = 'multiplex';
        const link = document.getElementById('downloadLink');
        if (latestResults.multiplex) {
            link.href = '/download/multiplex.json';
            link.classList.remove('d-none');
        }
        showMessage('三模式对比实验完成', 'success');
    } catch (err) {
        showMessage(err.message, 'danger');
    } finally {
        setBusy(false);
    }
}

window.addEventListener('resize', () => {
    durationChart.resize();
    holChart.resize();
    timelineChart.resize();
});

document.getElementById('startServerBtn').addEventListener('click', startServer);
document.getElementById('stopServerBtn').addEventListener('click', stopServer);
document.getElementById('runSingleBtn').addEventListener('click', runSingle);
document.getElementById('runAllBtn').addEventListener('click', runAll);

refreshServerStatus();
