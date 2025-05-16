
var optionsSpline = {
    series: [{
        name: 'series1',
        data: [31, 40, 28, 51, 42, 109, 100]
    }, {
        name: 'series2',
        data: [11, 32, 45, 32, 34, 52, 41]
    }],
    chart: {
        height: 300,
        type: 'area',
        zoom: {
            enabled: false
        }
    },
    dataLabels: {
        enabled: false
    },
    stroke: {
        curve: 'smooth'
    },
    xaxis: {
        type: 'datetime',
        categories: ["2018-09-19T00:00:00.000Z", "2018-09-19T01:30:00.000Z", "2018-09-19T02:30:00.000Z", "2018-09-19T03:30:00.000Z", "2018-09-19T04:30:00.000Z", "2018-09-19T05:30:00.000Z", "2018-09-19T06:30:00.000Z"]
    },
    tooltip: {
        x: {
            format: 'dd/MM/yy HH:mm'
        },
    },
};

var generateDayWiseTimeSeries = function (baseval, count, yrange) {
    var i = 0;
    var series = [];
    while (i < count) {
        var x = baseval;
        var y = Math.floor(Math.random() * (yrange.max - yrange.min + 1)) + yrange.min;

        series.push([x, y]);
        baseval += 86400000;
        i++;
    }
    console.log(series);

    return series;
}

var optionsStacked = {
    series: [
        {
            name: 'South',
            data: generateDayWiseTimeSeries(new Date('11 Feb 2017 GMT').getTime(), 20, {
                min: 10,
                max: 60
            })
        },
        {
            name: 'North',
            data: generateDayWiseTimeSeries(new Date('11 Feb 2017 GMT').getTime(), 20, {
                min: 10,
                max: 20
            })
        },
        {
            name: 'Central',
            data: generateDayWiseTimeSeries(new Date('11 Feb 2017 GMT').getTime(), 20, {
                min: 10,
                max: 15
            })
        }
    ],
    chart: {
        type: 'area',
        stacked: true,
        height: 300,
        zoom: {
            enabled: false
        },
        events: {
            selection: function (chart, e) {
                console.log(new Date(e.xaxis.min))
            }
        },
    },
    dataLabels: {
        enabled: false
    },
    stroke: {
        curve: 'smooth'
    },
    fill: {
        type: 'gradient',
        gradient: {
            opacityFrom: 0.6,
            opacityTo: 0.8,
        }
    },
    legend: {
        position: 'top',
        horizontalAlign: 'left'
    },
    xaxis: {
        type: 'datetime'
    },
};

optionsSpline['title'] = { align: 'left', text: '' };
optionsStacked['title'] = { align: 'left', text: '' };

optionsSpline['title']['text'] = 'Caching - hits and miss';
var chart = new ApexCharts(document.querySelector("#chart-hits"), optionsSpline);
chart.render();

optionsSpline['title']['text'] = 'Saves and Cleans';
var chart = new ApexCharts(document.querySelector("#chart-cleans"), optionsSpline);
chart.render();

optionsSpline['title']['text'] = 'By Query Types';
var chart = new ApexCharts(document.querySelector("#chart-queries"), optionsStacked);
chart.render();

optionsSpline['title']['text'] = 'By SQL Statement';
var chart = new ApexCharts(document.querySelector("#chart-statements"), optionsStacked);
chart.render();

optionsSpline['title']['text'] = 'By Connected IP';
var chart = new ApexCharts(document.querySelector("#chart-ips"), optionsStacked);
chart.render();
