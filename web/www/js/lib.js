/**
 * Realiza una solicitud HTTP a una URL y devuelve el JSON parseado.
 * @param { string } url - La URL a la que se realizará la petición.
 * @param { number } [timeout = 5000] - Tiempo máximo de espera en milisegundos(opcional).
 * @returns { Promise < any >} - Promesa que resuelve con el JSON parseado.
 * @throws { Error } - Lanza errores en caso de fallo en la solicitud, timeout o parseo.
 *
 *
 * Sample usage:
 * fetchJson('https://api.example.com/data')
 * .then(data => {
 *   console.log('✅:', data);
 * })
 * .catch(error => {
 *   console.error('❌ Error...:', error.message);
 * });
 *
 */
async function fetchJson(url, timeout = 5000) {
    // Configura un timeout para evitar bloqueos prolongados
    const timeoutPromise = new Promise((_, reject) => {
        setTimeout(() => reject(new Error('Timeout!')), timeout);
    });

    // Realiza la solicitud con control de timeout
    const response = await Promise.race([
        fetch(url),
        timeoutPromise
    ]);

    // Verifica si la respuesta es exitosa (código 200-299)
    if (!response.ok) {
        throw new Error(`Network Error: ${response.status} ${response.statusText}`);
    }

    // Parsea la respuesta JSON
    const data = await response.json();

    // Verifica si la respuesta contiene datos válidos
    if (typeof data !== 'object' || data === null) {
        throw new Error('Invalid JSON');
    }

    return data;
}

function createGraph(div, title, height, series) {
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
            height: height,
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
        series: series,
        noData: {
            text: 'Loading...'
        }
    };

    var chart = new ApexCharts(document.querySelector(div), options);
    chart.render();
    return chart
}

