var gravityPresets = {
    Jupiter: -24.9,
    Neptune: -11.1,
    Earth: -9.81,
    Mars: -3.7,
    Moon: -1.6,
    Zero: 0
};

var weatherPresets = {
    clear: { clouds: 0.05, fog: 0.0005 },
    cloudy: { clouds: 0.75, fog: 0.002 },
    foggy: { clouds: 0.5, fog: 0.015 }
};

var environmentLabels = {
    time: function (value) {
        var minutes = Math.round(value * 60) % 1440;
        return ('0' + Math.floor(minutes / 60)).slice(-2) + ':' + ('0' + minutes % 60).slice(-2);
    },
    clouds: function (value) { return Math.round(value * 100) + ' %'; },
    fog: function (value) { return Math.round(value / 0.03 * 100) + ' %'; },
    wind: function (value) { return Math.round(value * 3.6) + ' km/h'; },
    gravity: function (value) { return value.toFixed(1) + ' m/s²'; }
};

function showEnvironmentValue(name, value) {
    $('#' + name).val(value);
    $('#' + name + 'Output').text(environmentLabels[name](value));
}

function setEnvironmentValue(name, value) {
    showEnvironmentValue(name, value);
    beamng.sendGameEngine('beamNGSetEnvironment("' + name + '", "' + value + '");');
}

function setEnvironmentValues(values) {
    $.each(values, setEnvironmentValue);
}

function receiveEnvironment(values) {
    $.each(values, showEnvironmentValue);
}

$(document).ready(function () {
    $('input[type=range]').on('input', function () {
        setEnvironmentValue(this.id, parseFloat(this.value));
    });
    $('[data-weather]').click(function () {
        setEnvironmentValues(weatherPresets[$(this).data('weather')]);
    });
    $.each(gravityPresets, function (name, value) {
        $('<button></button>').text(name).appendTo('.presets').click(function () {
            setEnvironmentValue('gravity', value);
        });
    });
    $('#resetEnvironment').click(function () {
        beamng.sendGameEngine('beamNGResetEnvironment();');
        beamng.sendGameEngine('beamNGExecuteJS("receiveEnvironment(" @ beamNGGetEnvironment() @ ");", 1);');
    });
    beamng.sendGameEngine('beamNGExecuteJS("receiveEnvironment(" @ beamNGGetEnvironment() @ ");", 1);');
});
