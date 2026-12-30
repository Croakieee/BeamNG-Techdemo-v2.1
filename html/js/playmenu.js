var dashboard;
var actionmenu;

$(document).ready(function () {
    function vehicleAction(title, command) {
        return {
            title: title,
            onclick: function () {
                beamng.sendActiveObjectLua(command);
                actionmenu.hide();
            }
        };
    }

    function gameAction(title, command) {
        return {
            title: title,
            onclick: function () {
                beamng.sendGameEngine(command);
                actionmenu.hide();
            }
        };
    }

    dashboard = new Freeroam();
    actionmenu = new ActionMenu([
        vehicleAction("Lights", "electrics.toggle_lights()"),
        vehicleAction("Left signal", "electrics.toggle_left_signal()"),
        vehicleAction("Right signal", "electrics.toggle_right_signal()"),
        vehicleAction("Hazard lights", "electrics.toggle_warn_signal()"),
        vehicleAction("Shifter mode", "drivetrain.toggleShifterMode()"),
        gameAction("Camera", "beamNGCameraToggle();"),
        gameAction("Pause", "beamNGTogglePhysics();"),
        gameAction("Reset", "beamNGResetPhysics();")
    ]);
    actionmenu.hide();
});

function showMetrics(text) {
    var panel = $('#metrics');
    if (!text) {
        panel.remove();
        return;
    }
    if (!panel.length)
        panel = $('<div id="metrics"></div>').css({
            position: 'absolute', left: 8, top: 8, padding: '4px 8px', color: 'white', background: 'rgba(0,0,0,0.6)', font: '13px monospace'
        }).appendTo('body');
    panel.text(text);
}
