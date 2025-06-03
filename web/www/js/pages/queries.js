new DataTable('#queries', {
    paging: false,
    scrollCollapse: false,
    scrollY: '256vh',
    scrollX: false
});

document.getElementById('duration').onchange = function () {
    window.location = "/queries/" + this.value;
};
