// ECharts 연동. Blazor(Chart.razor)가 요소 id와 option을 넘긴다.
window.tmChart = (() => {
    const charts = new Map();

    window.addEventListener("resize", () => {
        for (const chart of charts.values()) {
            chart.resize();
        }
    });

    return {
        render(id, option) {
            const element = document.getElementById(id);
            if (!element) {
                return;
            }

            let chart = charts.get(id);
            if (!chart) {
                chart = echarts.init(element);
                charts.set(id, chart);
            }

            option.tooltip = option.tooltip || {};
            option.tooltip.valueFormatter = (value) =>
                typeof value === "number" ? value.toLocaleString("en-US", { maximumFractionDigits: 3 }) : value;
            chart.setOption(option, true);
        },

        dispose(id) {
            const chart = charts.get(id);
            if (chart) {
                chart.dispose();
                charts.delete(id);
            }
        },
    };
})();
