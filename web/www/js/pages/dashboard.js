
function createGraph(div, title) {
    var options = {
        chart: {
            type: 'area',
            stacked: false,
            zoom: {
                enabled: false
            },
            animations: {
                enabled: false
            },
            height: 350,
        },
        dataLabels: {
            enabled: false,
        },
        stroke: {
            curve: 'smooth',
        },
        xaxis: {
            labels: {
                formatter: function (value) {
                    d = new Date(value);
                    return d.toString().slice(16, 24);
                },
            },
        },
        tooltip: {
            x: {
                formatter: function (value) {
                    d = new Date(value);
                    return d.toString().slice(16, 24);
                },
            },
        },
        fill: {
            type: 'gradient',
            gradient: {
                shadeIntensity: 1,
                inverseColors: false,
                opacityFrom: 0.45,
                opacityTo: 0.05,
                stops: [20, 100, 100, 100]
            },
        },
        title: {
            align: 'left',
            text: title,
        },

        legend: {
            position: 'top',
            horizontalAlign: 'right',

        },
        series: [],
        noData: {
            text: 'Loading...'
        }
    };

    var chart = new ApexCharts(document.querySelector(div), options);
    chart.render();
    return chart
}

const page = {
    hits_chart: createGraph("#chart-hits", "Hits and Misses"),
    cleans_chart: createGraph("#chart-cleans", "Saves and Cleans"),
    sql_chart: createGraph("#chart-statements", "By SQL"),
    ips_chart: createGraph("#chart-ips", "By IPs"),

    secs_to_show: 5 * 60,

    refresh() {
        fetchJson(`/dashboard/json/${this.secs_to_show}`)
            .then(data => {
                // console.log(data);

                this.hits_chart.updateSeries(data.reports.hit_and_miss.filter(el => el !== null));
                this.cleans_chart.updateSeries(data.reports.saves_and_cleans.filter(el => el !== null));
                this.sql_chart.updateSeries(data.reports.by_sql.filter(el => el !== null));
                this.ips_chart.updateSeries(data.reports.by_ips.filter(el => el !== null));

                document.getElementById("connections").textContent = data.globals.connections;

                var hit_ratio = (data.globals.hit_ratio * 100).toLocaleString(undefined, { maximumFractionDigits: 1 });
                document.getElementById("hit_ratio").textContent = `${hit_ratio}%`;

                var qps = data.globals.queries_per_sec.toLocaleString(undefined, { maximumFractionDigits: 0 });
                document.getElementById("qps").textContent = qps;
            })
            .catch(error => {
                console.error('Error getting data...:', error.message);
            });
    }
}


function refresh() {
    // console.log(new Date().toLocaleString());
    page.refresh();
}

const selectDuration = document.getElementById("duration");
selectDuration.addEventListener("change", function (event) {
    // console.log("change duration");
    page.secs_to_show = event.target.value;
    page.refresh();
});

const selectRefresh = document.getElementById("refresh");
selectRefresh.addEventListener("change", function (event) {
    // console.log("change refresh")
    window.clearInterval(interval)
    if (event.target.value > 0) {
        interval = window.setInterval(refresh, event.target.value * 1000);
        page.refresh();
    }
});

page.refresh();
let interval = window.setInterval(refresh, selectRefresh.value * 1000);
