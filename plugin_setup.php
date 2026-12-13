<?
// The game list lives in config/plugin.fpp-arcade.json as {"games": [...]},
// each {enabled, game, model, overlay, options: [{name, value}]}. The plugin
// watches that file, so saving here applies without restarting FPP. Games
// are numbered per model in file order, which is what "FPP Arcade Select
// Game" counts, so the page groups them by model and keeps that order.
$cfgFile = $settings['configDirectory'] . "/plugin.fpp-arcade.json";
$arcadeConfig = ["games" => []];
if (file_exists($cfgFile)) {
    $saved = json_decode(file_get_contents($cfgFile), true);
    if (is_array($saved) && isset($saved["games"]) && is_array($saved["games"])) {
        $arcadeConfig = $saved;
    }
}
$pluginName = basename(dirname(__FILE__));
?>

<style>
#arcadePage { max-width: 980px; }
#arcadePage .arcadeIntro { margin: 0 0 12px 0; }
#arcadePage .arcadeStatus { padding: 8px 12px; margin: 8px 0 12px 0; border-left: 5px solid #888; background: rgba(128,128,128,0.12); }
#arcadePage .arcadeStatus div { margin: 2px 0; }
#arcadePage .arcadeStatus b { display: inline-block; min-width: 190px; }
#arcadePage .arcadeError { color: #d9534f; margin-left: 10px; }
#arcadePage .arcadeDirty { color: #d98e04; margin-left: 10px; display: none; }
#arcadePage h3 { margin: 26px 0 8px 0; font-size: 1.15em; }
#arcadePage h3 .count { opacity: 0.6; font-weight: normal; font-size: 0.85em; margin-left: 8px; }
#arcadePage .modelHint { opacity: 0.7; font-size: 0.88em; margin: -4px 0 8px 0; }

/* One card per game. */
#arcadePage .game { border: 1px solid rgba(128,128,128,0.45); border-radius: 6px; margin: 0 0 10px 0; }
#arcadePage .game.off { opacity: 0.55; }
#arcadePage .gameHead { display: flex; align-items: center; gap: 10px; padding: 8px 10px; flex-wrap: wrap;
    background: rgba(128,128,128,0.12); border-radius: 6px 6px 0 0; }
#arcadePage .gameNum { font-weight: bold; font-size: 1.1em; min-width: 26px; text-align: center;
    border-radius: 4px; background: rgba(128,128,128,0.3); padding: 1px 4px; }
#arcadePage .gameName { font-weight: bold; font-size: 1.05em; }
#arcadePage .gameHead .spacer { flex: 1 1 auto; }
#arcadePage .gameHead label { margin: 0; font-weight: normal; white-space: nowrap; }
#arcadePage .gameHead .buttons { min-width: 34px; margin: 0; }
#arcadePage .gameBody { padding: 4px 12px 10px 12px; }
#arcadePage .gameAbout { opacity: 0.8; font-size: 0.92em; margin: 6px 0 4px 0; }
#arcadePage .gameControls { font-size: 0.88em; margin: 0 0 6px 0; }
#arcadePage .gameControls span { display: inline-block; border: 1px solid rgba(128,128,128,0.6); border-radius: 3px;
    padding: 0 5px; margin: 1px 2px; font-family: monospace; }
#arcadePage table.opts { border-collapse: collapse; width: 100%; table-layout: fixed; }
#arcadePage table.opts td { padding: 5px 0; vertical-align: top; }
#arcadePage table.opts td:first-child { width: 210px; padding-right: 16px; padding-top: 8px; }
#arcadePage table.opts input[type=number] { width: 90px; }
#arcadePage table.opts input[type=text] { width: 100%; max-width: 420px; box-sizing: border-box; }
#arcadePage .hint { opacity: 0.7; font-size: 0.88em; margin-top: 3px; max-width: 560px; }
#arcadePage .noOpts { opacity: 0.6; font-size: 0.9em; margin: 6px 0; }
#arcadePage .addRow { display: flex; gap: 8px; align-items: center; flex-wrap: wrap; margin-top: 8px; }
#arcadePage details { margin-top: 26px; }
/* A card per controller speaker. */
#arcadePage .spk { border: 1px solid rgba(128,128,128,0.45); border-radius: 6px; padding: 8px 10px; margin: 0 0 8px 0; }
#arcadePage .spkHead { display: flex; gap: 10px; align-items: center; flex-wrap: wrap; }
#arcadePage .spkHead .spacer { flex: 1 1 auto; }
#arcadePage .spkInfo { opacity: 0.75; font-size: 0.9em; }
#arcadePage .spkRow { display: flex; gap: 8px 18px; align-items: center; flex-wrap: wrap; margin-top: 6px; }
#arcadePage .spkRow label { margin: 0; font-weight: normal; white-space: nowrap; }
#arcadePage .spkRow input[type=range] { width: 160px; vertical-align: middle; display: inline-block; }
#arcadePage .spkSet { margin-top: 8px; padding-top: 6px; border-top: 1px solid rgba(128,128,128,0.3); }
#arcadePage .spkMsg { font-size: 0.88em; opacity: 0.8; }
#arcadePage .demoBar { display: flex; gap: 8px; align-items: center; flex-wrap: wrap; }
#arcadePage .gDemo { font-size: 0.9em; opacity: 0.85; white-space: nowrap; }
#arcadePage .gDemo .buttons { min-width: 0; padding: 0 6px; }
#arcadePage summary { cursor: pointer; font-weight: bold; font-size: 1.15em; }
/* Phones: labels above controls, and the card header wraps. */
@media (max-width: 640px) {
    #arcadePage table.opts, #arcadePage table.opts tbody, #arcadePage table.opts tr, #arcadePage table.opts td { display: block; width: auto; }
    #arcadePage table.opts td:first-child { width: auto; padding: 8px 0 2px 0; font-weight: 600; }
    #arcadePage table.opts td { padding: 2px 0 6px 0; }
    #arcadePage .arcadeStatus b { display: block; }
}
</style>

<div id="arcadePage" class="settings">
<p class="arcadeIntro">Games played on Pixel Overlay Models. Each model has its own numbered list of games: the
Select button steps through them, and the <i>FPP Arcade Select Game</i> command picks one by number.
Buttons and joysticks are set up on <a href="plugin.php?plugin=<?= $pluginName ?>&page=joysticks.php">FPP Arcade Joysticks</a>.
Saving applies straight away, without restarting FPP, and stops any game being played.</p>

<div id="arcadeStatus" class="arcadeStatus">Checking...</div>

<div>
    <input type="button" value="Save" class="buttons genericButton" onclick="arcadeSave();">
    <span id="arcadeDirty" class="arcadeDirty">Unsaved changes</span>
    <span id="arcadeError" class="arcadeError"></span>
</div>

<h3>Sound</h3>
<table class="opts" id="arcadeSound">
<tr><td>Sound effects</td><td><input type="checkbox" id="sndEnabled">
    <div class="hint">Plays each game's sound files from <code>media/plugindata/fpp-arcade/sounds/&lt;game&gt;/</code>
    (the game's name in lower case, no spaces: <code>breakout</code>, <code>mazechase</code>). A game with no files there is silent.</div></td></tr>
<tr><td>Speaker</td><td><select id="sndDevice">
        <option value="auto">Automatic (the player's first sound card)</option>
<?
// The player's sound cards, by ALSA's own name for each (which stays the same
// when the card numbers change), so a player with onboard sound and a USB
// card can say which. /proc/asound/cards: " 1 [Device         ]: USB-Audio - USB Audio Device".
if (is_readable('/proc/asound/cards')) {
    foreach (file('/proc/asound/cards') as $line) {
        if (preg_match('/^\s*\d+\s+\[(\S+)\s*\]:\s*(.*?)\s*$/', $line, $m) && stripos($m[2], 'Dummy') === false) {
            $what = preg_replace('/^.*? - /', '', $m[2]);
            echo '        <option value="plughw:CARD=' . htmlspecialchars($m[1]) . ',DEV=0">' . htmlspecialchars($what) . "</option>\n";
        }
    }
}
?>
        <option value="none">None - stream only</option>
    </select>
    <div class="hint">Use a card FPP isn't playing the show's audio on. A USB sound card can be plugged in at any time;
    it's picked up within a few seconds.</div></td></tr>
<tr><td>Volume (%)</td><td><input type="number" id="sndVolume" min="0" max="100" step="5"></td></tr>
<tr><td>Late sounds</td><td>Skip a short sound arriving more than <input type="number" id="sndLate" min="0" max="5000" step="10" style="width: 80px"> ms late
    <div class="hint">For the controller speakers: now and then the Wi-Fi holds a packet up, and a bounce heard after the bounce is
    worse than none. Sounds of a second or more always play. 0 plays every sound, however late. A speaker can have its own
    (its Settings below).</div></td></tr>
<tr><td>Stream to</td><td><input type="text" id="sndHost" placeholder="computer's IP address" style="width: 200px">
    port <input type="number" id="sndPort" min="1" max="65535" style="width: 90px">
    <div class="hint">Sends the game sounds over the network too, for the Matrix Viewer on a Mac to play (turn on Game sound in its
    settings, same port). Leave blank when the speaker is on the player.</div></td></tr>
<tr><td>Controller speakers</td><td><div id="sndSpeakers">Looking...</div>
    <div class="hint">ESP32 speakers built into the controllers (see <code>speaker/README.md</code> in the plugin). Each plays the sounds of
    the model it's set to, from its own copy of the files, which it fetches from here. The controls here go through FPP, so
    they work wherever this page does; the <b>FPP Arcade Speaker Volume</b> command sets volumes from a playlist or schedule.</div></td></tr>
</table>

<details id="arcadePedestalsBox">
<summary>Pedestals</summary>
<div class="hint">For arcade pedestals built with the controller speakers above, on more than one FPP player. Nothing here
is needed otherwise.</div>
<table class="opts" id="arcadePedestals">
<tr><td>Other players</td><td><input type="text" id="pedPeers" placeholder="fpp-arcade2.local, 192.168.1.52" style="width: 320px">
    <div class="hint">The other FPP players with pedestals, by name or address. A pedestal's controller joins whichever
    player's receiver is free, so after a player restarts two can end up on each other's screens. With each pedestal's
    speaker wired to its controller's X pad and given a pedestal number (speaker firmware 1.9, see
    <code>speaker/README.md</code>), the speaker taps X with that number, and a player sends the buttons of a pedestal that
    isn't its own to these players, where its speaker is. Players on this player's own network are reached without being
    listed. Set this on every player.</div></td></tr>
<tr><td>Tap button</td><td><input type="number" id="pedTapButton" min="0" max="31" style="width: 80px">
    <div class="hint">The controller button the taps arrive on, as the Controllers page numbers them: 0 for the SNES pads' X.
    It isn't passed to the games.</div></td></tr>
<tr><td>Now</td><td><div id="pedNow">Looking...</div></td></tr>
</table>
</details>

<h3>End shows</h3>
<table class="opts" id="arcadeShows">
<tr><td>Theme</td><td><select id="showTheme">
        <option value="date">By date</option>
        <option value="christmas">Christmas</option>
        <option value="halloween">Halloween</option>
        <option value="everyday">Everyday</option>
    </select>
    <div class="hint">How every game's end show looks and sounds. By date: Halloween in October, Christmas from 15 November
    to 6 January, Everyday the rest of the year. Controller speakers keep only the theme's end-show music, and fetch the other
    when it changes.</div></td></tr>
</table>

<h3>Open and closed</h3>
<table class="opts" id="arcadeHours">
<tr><td>Now</td><td><div id="hoursNow">Looking...</div>
    <div style="margin-top: 6px">
    <input type="button" value="Open" class="buttons" onclick="arcadeHoursRun('FPP Arcade Open', ['']);">
    <input type="button" value="Close" class="buttons" onclick="if (confirm('Close the arcade on every model now? A game being played gets 2 minutes to finish.')) arcadeHoursRun('FPP Arcade Close', ['', 'THANKS FOR PLAYING!', '5', '2', 'GAMES CLOSED']);">
    </div>
    <div class="hint">The arcade's hours are set by two FPP commands, <b>FPP Arcade Open</b> and <b>FPP Arcade Close</b>, so they
    go in FPP's Scheduler (a row of type Command) or in a playlist, on this player. Close lets a game being played finish
    (2 minutes unless the command says otherwise), then shows its message (THANKS FOR PLAYING!) for the command's minutes -
    through the post show, say - and then leaves the wall to the show: no games, demos or Orb Pop until Open, and a button
    only brings up GAMES CLOSED for a few seconds. It stays closed, or open, through a restart. A command runs once, at
    its row's start time, and a player that's off then misses it: give the Open row a Repeat (every 15 minutes, say) and
    the closing time as its end time, and it opens within that long of being switched on. Running Open while open, or
    Close while closed, changes nothing. The buttons here run the two commands for every model, with their usual
    settings. The Kinect plugin has <b>FPP Kinect On</b> and <b>FPP Kinect Off</b> to go beside them.</div></td></tr>
</table>

<h3>Demos</h3>
<table class="opts" id="arcadeDemos">
<tr><td>Play demos after (minutes idle)</td><td><input type="number" id="demoIdle" min="0" max="1440">
    <div class="hint">When nobody has played on a model for this long and it's showing the sequence (or the Kinect
    picture, or Orb Pop waiting with nobody in view), its games' saved demos play in turn, with PRESS START coming up over them now and then. Any button stops the
    demo and shows that game's title. 0: no demos. To make a demo, play a good game, then click <b>Save as its demo</b>
    under the model's name below: it keeps the start of the game being played, or of the last one, sounds and all.
    Orb Pop and Shape Fit have no demos.</div></td></tr>
<tr><td>When</td><td><select id="demoWhen">
        <option value="always">Any time</option>
        <option value="times">Only between set times</option>
        <option value="show">Only while the show is playing</option>
    </select>
    <span id="demoTimes">from <input type="time" id="demoFrom"> to <input type="time" id="demoTo"></span>
    <span id="demoShow">on <input type="text" id="demoShowHost" placeholder="this player" style="width: 200px"></span>
    <div id="demoNow"></div>
    <div class="hint">Keeps the demos off when nobody's out to see them, with the player left on in the day or overnight.
    Set times are this player's clock, and can run past midnight (from 16:30 to 01:00). The show is playing while the FPP
    player named here - the one that runs the show's playlist, by name or address, such as 192.168.1.50;
    blank for this player - is playing a playlist or sequence; it's asked every 5 seconds, and if it can't be reached
    there are no demos. A demo playing when the time is up finishes, and no other starts. Playing one from its card below
    works any time.</div></td></tr>
<tr><td>Only with a controller on</td><td><input type="checkbox" id="demoNeedController">
    <div class="hint">Demos play on a model only while its pedestal's controller is switched on: while the controller
    speaker's taps are coming through it, on this player's receiver or on another player's (which passes it on - that
    player needs this version too). With the controllers off or put away, the demos stay off. A controller with no
    speaker tapping it doesn't count.</div></td></tr>
<tr><td>Demo length (seconds)</td><td><input type="number" id="demoLength" min="10" max="600">
    <div class="hint">How much of the start of a game is recorded for its demo.</div></td></tr>
<tr><td>Between demos (minutes)</td><td><input type="number" id="demoBetween" min="0" max="1440">
    <div class="hint">How long the sequence plays between one demo and the next. 0: one straight after another.</div></td></tr>
</table>

<div id="arcadeModels"></div>

<h3>Add a game</h3>
<div class="addRow">
    <select id="arcadeAddGame"></select>
    on
    <select id="arcadeAddModel"></select>
    <input type="button" value="Add" class="buttons genericButton" onclick="arcadeAdd();">
</div>
<div class="hint">It goes at the end of that model's list. Click Save to keep it.<span id="arcadeKinectHint"> Orb Pop
and Shape Fit, played by standing in front of a Kinect, are offered here on a player with the FPP Kinect plugin.</span></div>
</div>

<script>
var arcadeConfig = <?= json_encode($arcadeConfig) ?>;
var ARCADE_SOUND_DEFAULTS = { enabled: false, device: 'auto', volume: 80, streamHost: '', streamPort: 5570, lateMs: 150 };
arcadeConfig.sound = $.extend({}, ARCADE_SOUND_DEFAULTS, arcadeConfig.sound || {});
arcadeConfig.shows = $.extend({ theme: 'date' }, arcadeConfig.shows || {});
arcadeConfig.demos = $.extend({ idle: 5, between: 0, length: 60, when: 'always', from: '16:00', to: '23:00', showHost: '',
                                needController: false },
                              arcadeConfig.demos || {});
arcadeConfig.pedestals = $.extend({ peers: '', tapButton: 0 }, arcadeConfig.pedestals || {});
var arcadeDemoInfo = {};   // by model: {last: {game, seconds}, demos: [{game, seconds}]}
var ARCADE_NO_DEMO = ['Orb Pop', 'Shape Fit'];
// The games played in front of a Kinect, offered under Add a game only on a
// player with the FPP Kinect plugin. One already in the list stays there.
var ARCADE_KINECT_GAMES = ['Orb Pop', 'Shape Fit'];
var ARCADE_HAS_KINECT = <?= is_dir(dirname(dirname(__FILE__)) . '/fpp-kinect') ? 'true' : 'false' ?>;
var arcadeModels = [];

// Every game, what it is, how it's played, and its options. Option names are
// what the game reads from the config, so they can't change (Tetris's
// "Colums" included).
var PS = { name: 'Pixel Scaling', label: 'Pixel scaling', type: 'number', def: 1, min: 1, max: 20,
           hint: 'Each game cell is this many LEDs square.' };
// For the games drawn on the shared canvas (ArcadeCanvas.h): 0 picks a scale from the model's size.
var PSA_HINT = 'How many LEDs each way a game pixel is, for a dense panel. 0 picks one: 1 on a model under 120 x 50, 2 on 128 x 64, 3 on 192 x 96.';
var PSA = { name: 'Pixel Scaling', label: 'Pixel scaling', type: 'number', def: 0, min: 0, max: 20, hint: PSA_HINT };
var PSA_FINE = { name: 'Pixel Scaling', label: 'Pixel scaling', type: 'number', def: 0, min: 0, max: 20,
                 hint: PSA_HINT + ' At 2 or more the game is drawn in finer detail, not just bigger.' };
var PW = { name: 'Playfield Width', label: 'Playfield width', type: 'number', def: 0, min: 0, max: 500, hint: 'In game cells. 0 fills the model.' };
var PH = { name: 'Playfield Height', label: 'Playfield height', type: 'number', def: 0, min: 0, max: 500, hint: 'In game cells. 0 fills the model.' };
var LIVES = { name: 'Lives', label: 'Lives', type: 'number', def: 3, min: 1, max: 9 };
// Extra Life, for the games with levels and lives; what = 'levels', 'waves'...
function EXTRA(what) {
    return { name: 'Extra Life', label: 'Extra life every (' + what + ')', type: 'number', def: 3, min: 0, max: 99,
             hint: 'A life for every so many ' + what + ' cleared, given as the next one starts. 0 for none.' };
}
var YESNO = [['1', 'Yes'], ['0', 'No']];

var ARCADE_GAMES = {
    'Tetris': { about: 'Falling blocks.', controls: ['Left/Right move', 'Up or A rotate', 'B rotate back', 'Down faster'],
        options: [{ name: 'Rows', label: 'Rows', type: 'number', def: 20, min: 0, max: 50, hint: '0 fills the model.' },
                  { name: 'Colums', label: 'Columns', type: 'number', def: 11, min: 0, max: 30, hint: '0 fills the model.' }, PS] },
    'Pong': { about: 'Two paddles, one ball.', controls: ['Up/Down: player 1', 'Left/Right or B/A: player 2 (see Controls)'],
        options: [PS, { name: 'Controls', label: 'Controls', type: 'select', def: '1',
                        choices: [['1', 'Up/Down and Left/Right'], ['2', 'Up-Left/Down-Left and Up-Right/Down-Right'], ['3', 'Up/Left and Right/Down'],
                                  ['4', 'Two players: Up/Down on two controllers, or Up/Down and B/A (B up, A down)']],
                        hint: 'Which buttons move each paddle. Needs the Released events too. With two controllers, the second player\'s is the one whose name on the Joysticks page ends in 2, with its stick or pad mapped to FPP Arcade Axis.' },
                  { name: 'Top Speed', label: 'Fastest ball', type: 'number', def: 1.8, min: 1, max: 5, step: 0.1,
                    hint: 'The ball speeds up steadily as the game goes on, to this many times its starting speed. 1 keeps it the same.' },
                  { name: 'Speed Up', label: 'Seconds to top speed', type: 'number', def: 90, min: 5, max: 1800,
                    hint: 'Seconds of play before the ball is at its fastest. Points don\'t slow it back down.' }, PW, PH] },
    'Snake': { about: 'Eat, grow, and don\'t hit yourself. A second player joins with A or B for a duel.',
        controls: ['Directions steer', 'A/B: the second snake (B turns left, A right)'], options: [PS, PW, PH] },
    'Breakout': { about: 'Bat the ball into the bricks, with power-ups.', controls: ['Left/Right move', 'A/B release or fire'],
        options: [{ name: 'Brick Width', label: 'Brick width', type: 'number', def: 0, min: 0, max: 10, hint: 'LEDs. 0 picks one.' },
                  { name: 'Brick Spacing', label: 'Gap between bricks', type: 'select', def: '1', choices: YESNO, hint: 'Side by side.' },
                  { name: 'Row Gap', label: 'Gap between rows', type: 'select', def: '0', choices: YESNO,
                    hint: 'No stacks the rows edge to edge, Arkanoid style, with bricks twice as tall where they fit, under an open strip the ball can get into.' },
                  { name: 'Space Above', label: 'Space above bricks', type: 'number', def: 3, min: 0, max: 50,
                    hint: 'LEDs open above the top row when rows are stacked.' },
                  { name: 'Max Bricks', label: 'Most bricks per row', type: 'number', def: 0, min: 0, max: 100, hint: '0 uses each level\'s own.' },
                  { name: 'Paddle Width', label: 'Paddle width', type: 'number', def: 0, min: 0, max: 100, hint: 'LEDs. 0 picks one.' },
                  { name: 'Ball Speed', label: 'Ball speed', type: 'number', def: 0.8, min: 0.1, max: 5, step: 0.1, hint: '0.8 is normal (it was 1).' },
                  { name: 'Top Speed', label: 'Fastest ball', type: 'number', def: 1.3, min: 1, max: 5, step: 0.1,
                    hint: 'Each level is 10% faster (the paddle too), up to this many times level 1. 1.3 is reached at level 4.' },
                  { name: 'Paddle Speed', label: 'Paddle speed', type: 'number', def: 1.4, min: 0.3, max: 3, step: 0.05,
                    hint: 'How fast the paddle moves at level 1; it speeds up with the ball from there. 1 is the original speed.' },
                  { name: 'Capsule Chance', label: 'Capsule chance', type: 'number', def: 20, min: 0, max: 100,
                    hint: 'Percent of broken bricks that drop a power-up capsule, as in Arkanoid one at a time, none during triple ball.' },
                  { name: 'Boss Hits', label: 'Final boss hits', type: 'number', def: 16, min: 0, max: 99,
                    hint: 'After level 15, an evil snowman throwing snowballs: the hits it takes to beat him. 0 leaves him out.' },
                  { name: 'Playfield Width', label: 'Playfield width', type: 'number', def: 0, min: 0, max: 500, hint: 'In cells. 0 fits the bricks.' },
                  { name: 'Win Credits', label: 'Credits when won', type: 'select', def: '1', choices: YESNO,
                    hint: 'After the last level: YOU WON!, fireworks, a little story and rolling credits, as long as the WonGame music.' },
                  { name: 'Special Thanks', label: 'Special thanks', type: 'text', def: 'SANTA|RUDOLPH',
                    hint: 'Names under SPECIAL THANKS in the credits, separated by |. Blank leaves it out.' },
                  { name: 'Credits', label: 'Credits lines', type: 'text', def: 'THANKS FOR PLAYING|MERRY CHRISTMAS',
                    hint: 'Your lines at the end of the rolling credits, separated by |. Letters, numbers and : ! . , - \' only.' }] },
    'Stick Bridge': { about: 'Hold to grow a candy cane up from your gift box, let go to drop it across the gap, and walk over; land it on the red bow for a PERFECT. Two players split the wall.',
        controls: ['Hold any direction (or A/B) to grow, let go to drop', 'The other control before the first drop: two players'], options: [PSA] },
    'Sky Jump': { about: 'Blast off and keep climbing on coins and blasts; a star smashes through clouds, bats and meteors. Fall off the bottom and it\'s over. Two players race side by side on the same course.',
        controls: ['Up launch, Left/Right steer', 'A/B: launch, B left, A right', 'The other control before launch (or just after): a race'],
        options: [{ name: 'Lives', label: 'Lives', type: 'number', def: 1, min: 1, max: 9, hint: 'Falls each climber can take; all but the last blast it back up from the bottom.' },
                  { name: 'Speed', label: 'Speed (%)', type: 'number', def: 100, min: 50, max: 200, hint: 'The pace of the whole game. Lower is easier to follow on the wall.' }, PSA] },
    'Reindeer Run': { about: 'An endless runner on a snowy night: jump the logs, presents, snowmen and creeks, duck the boughs, icicles and owls, and grab candy canes. A second reindeer joins in a lane of its own.',
        controls: ['Up jump (hold: higher), Down duck', 'A/B: a second reindeer (A jump, B duck)'],
        options: [{ name: 'Speed', label: 'Speed (%)', type: 'number', def: 100, min: 25, max: 300, hint: 'Slows or speeds up the whole game, jumps included, so it plays the same with more or less time to react.' },
                  { name: 'Speed Up', label: 'Seconds to top speed', type: 'number', def: 80, min: 10, max: 900, hint: 'How long the run takes to reach top speed, in six steps.' }, PSA] },
    'Road Race': { about: 'Drive down a snowy road past the traffic as it speeds up: presents for points, turbo stars, a snowplough and oncoming cars. A second player joins with the other control and the wall splits into two roads.',
        controls: ['Up/Down: change lane (alone, Right faster, Left brake)', 'B/A: the blue car (B up, A down)', 'The other control any time: a second car joins'],
        options: [LIVES, PSA] },
    'Snowball Fight': { about: 'Two teams of elves on snowy hills over icy water take turns throwing snowballs against the wind, like the artillery games with worms: walk, hop, aim, throw. Every snowball blows a crater in the snow and knocks elves away from the blast - off ledges and into the water. The last team standing wins. Alone, the computer plays green.',
        controls: ['On your turn: Left/Right walk, B hop', 'Up/Down aim, hold A to charge, let go to throw', 'A at the start of the computer\'s turn: play that team'],
        options: [{ name: 'Elves', label: 'Elves a team', type: 'number', def: 3, min: 1, max: 3, hint: 'Two at most on a wall under 40 wide.' },
                  { name: 'Health', label: 'Health each elf', type: 'number', def: 4, min: 1, max: 9, hint: 'A direct hit costs 2, a near miss or a hard landing 1; the water, all of it.' },
                  { name: 'Turn Time', label: 'Turn time (seconds)', type: 'number', def: 20, min: 5, max: 60, hint: 'Seconds to walk, aim and throw before the turn passes.' },
                  { name: 'Wind', label: 'Strongest wind', type: 'number', def: 5, min: 0, max: 10, hint: '0 for no wind; 5 drifts a throw across the wall about 9 LEDs.' },
                  { name: 'Computer Skill', label: 'Computer skill', type: 'number', def: 3, min: 1, max: 5, hint: 'How well the computer aims when it plays the green elf.' }, PSA] },
    'Frogger': { about: 'Hop across the road and the river.', controls: ['Directions hop', 'A traffic faster', 'B traffic slower'],
        options: [PS, { name: 'Lanes', label: 'Lanes', type: 'number', def: 5, min: 1, max: 20 },
                  { name: 'River Speed', label: 'River speed', type: 'number', def: 1, min: 1, max: 10 },
                  { name: 'Road Speed', label: 'Road speed', type: 'number', def: 1, min: 1, max: 10 },
                  { name: 'Speed Variability', label: 'Speed variety (%)', type: 'number', def: 20, min: 0, max: 100, hint: 'How much lanes differ from each other.' },
                  EXTRA('levels'), PW, PH] },
    'Orb Pop': { about: 'Kinect: pop drifting orbs by touching them. Shows people as flickering light between rounds. Needs the FPP Kinect plugin on the same model. Overlay Transparent plays it over the sequence, dimmed by its Sequence setting (or the Kinect plugin\'s Sequence Brightness: use one, not both).',
        controls: ['Stand in view: bubbles to pop', 'A a timed round', 'Start pause'],
        options: [{ name: 'Brightness', label: 'Brightness (%)', type: 'number', def: 50, min: 1, max: 100 },
                  { name: 'Palette', label: 'Palette', type: 'select', def: 'Frost', choices: [['Frost', 'Frost'], ['Christmas', 'Christmas']] },
                  { name: 'Round Length', label: 'Round length (seconds)', type: 'number', def: 45, min: 10, max: 600 },
                  { name: 'Step Up', label: 'When someone steps up', type: 'select', def: '0',
                    choices: [['0', 'Bubbles to pop (no timer)'], ['1', 'A timed round']],
                    hint: 'Bubbles to pop: whoever stands in view gets bubbles drifting in to pop, with no countdown, timer or score, until they leave. A timed round: a 3-2-1 countdown and a round against the clock. A or B starts a timed round either way.' },
                  { name: 'Start After', label: 'Start after (seconds in view)', type: 'number', def: 2, min: 0, max: 60 },
                  { name: 'Sensitivity', label: 'Sensitivity (% of LEDs)', type: 'number', def: 3, min: 1, max: 100, hint: 'How much of the matrix someone must cover to count.' },
                  { name: 'Start Automatically', label: 'Start automatically', type: 'select', def: '0',
                    choices: [['0', 'No'], ['1', 'Yes'], ['2', 'When it was the last game played']],
                    hint: 'Yes: takes over the model whenever it shows the plain Kinect picture. When it was the last game played: its ambient mode comes back when someone is in view, but only if Orb Pop was the last game played on this model. No: the Kinect picture stays until a button starts Orb Pop.' },
                  { name: 'Dim Sequence', label: 'Dim the sequence', type: 'select', def: '1',
                    choices: [['1', 'Only while someone is in view'], ['0', 'The whole time it runs']],
                    hint: 'With Overlay Transparent, how its Sequence % applies. Only while someone is in view: the show stays at full brightness until someone steps up, like the Kinect plugin\'s option of the same name.' },
                  { name: 'Stay Dimmed', label: 'Stay dimmed for (seconds)', type: 'number', def: 10, min: 0, max: 600,
                    hint: 'After the last person leaves view, before the sequence fades back up.' }] },
    'Shape Fit': { about: 'Kinect: fill a pose outline with your body before the countdown. Five rounds. Needs the FPP Kinect plugin on the same model.',
        controls: ['Any button start', 'Start pause'],
        options: [{ name: 'Shape Size', label: 'Shape size (% of height)', type: 'number', def: 85, min: 30, max: 100 },
                  { name: 'Seconds', label: 'Seconds per pose', type: 'number', def: 6, min: 2, max: 20 }] },
    'Asteroid Orbit': { about: 'Fly through asteroids that pull on you. Land gently to reload; a black hole leads to the next sector.',
        controls: ['Directions thrust (hold)', 'A fire', 'B shockwave'],
        options: [{ name: 'Asteroids', label: 'Asteroids at the start', type: 'number', def: 0, min: 0, max: 12, hint: '0 fits the model.' },
                  { name: 'Gravity', label: 'Gravity (%)', type: 'number', def: 100, min: 0, max: 300 }, LIVES,
                  EXTRA('sectors'), PSA] },
    'Maze Chase': { about: 'Eat the dots, dodge the ghosts. A new maze every level.', controls: ['Directions turn'],
        options: [LIVES, { name: 'Lives Per Level', label: 'Extra lives each level', type: 'number', def: 2, min: 0, max: 9,
                           hint: 'Lives earned for clearing a level, given as the next one starts (up to 9 in all). 0 for none.' },
                  { name: 'Narrow From', label: 'Narrow maze from level', type: 'number', def: 4, min: 0, max: 99,
                           hint: 'Levels before this have paths two LEDs wide; from this level on, one LED. 0 keeps them wide.' }, PSA] },
    'Barrel Climb': { about: 'Climb the girders and reach the person at the top while barrels roll down.',
        controls: ['Left/Right walk (hold)', 'Up/Down climb', 'A jump'],
        options: [LIVES, EXTRA('levels'),
                  { name: 'Barrels Every', label: 'Barrels every (seconds)', type: 'number', def: 6, min: 1, max: 30, step: 0.1,
                    hint: 'How often the ape throws on level 1.' },
                  { name: 'Barrels Sooner', label: 'Sooner each level (seconds)', type: 'number', def: 0.6, min: 0, max: 10, step: 0.1,
                    hint: 'How much more often it throws on each new level. 0 keeps it the same.' },
                  { name: 'Fastest Barrels', label: 'Fastest (seconds)', type: 'number', def: 3.2, min: 0.8, max: 20, step: 0.1,
                    hint: 'The quickest it ever gets.' },
                  { name: 'Short From', label: 'More girders from level', type: 'number', def: 6, min: 0, max: 99,
                    hint: 'From this level the climber is two LEDs tall and the girders closer together, so there are more of them to climb (six on a 25-tall wall, from five). 0 keeps three-LED climbers.' }, PSA] },
    'Star Defenders': { about: 'Hold off the marching aliens from behind the shields. A new formation each wave, armoured aliens from wave 4, divers from wave 3, and capsules to catch for new weapons.',
        controls: ['Left/Right move (hold)', 'A fire', 'B laser'],
        options: [LIVES, EXTRA('waves'), { name: 'Start Wave', label: 'Start at wave', type: 'number', def: 1, min: 1, max: 99,
                           hint: 'Higher starts harder: later formations, armour and divers.' }, PSA] },
    'Stacker': { about: 'Drop the sliding row onto the stack; the overhang falls off. Two players race side by side.',
        controls: ['Directions or A/B drop', 'The other control at a level start: a race'], options: [PSA] },
    'Flap': { about: 'Flap through the gaps in the pipes, one bird or two.', controls: ['Up: the yellow bird', 'A/B: the blue bird'], options: [PSA_FINE] },
    'Light Memory': { about: 'Repeat the growing sequence of lit triangles.', controls: ['Directions, one per triangle'], options: [PSA] }
};

// The end show (fireworks, the score, a little story and credits) every game
// but Breakout has; Breakout has its credits. Each game's Good Game mark: its
// default and what it measures.
var ENDSHOW_GOOD = {
    'Tetris': [5, 'Level reached'], 'Pong': [3, 'Points the winner wins by'], 'Snake': [20, 'Length reached'],
    'Frogger': [4, 'Level reached'], 'Maze Chase': [3, 'Level reached'], 'Asteroid Orbit': [4, 'Sector reached'],
    'Barrel Climb': [3, 'Level reached'], 'Star Defenders': [5, 'Wave reached'], 'Stacker': [3, 'Level reached'],
    'Flap': [15, 'Pipes passed'], 'Light Memory': [10, 'Rounds repeated'], 'Orb Pop': [50, 'Score in a round'],
    'Shape Fit': [300, 'Total score'],
    'Stick Bridge': [10, 'Score (bridges, plus a point per perfect landing)'], 'Sky Jump': [600, 'Score'],
    'Reindeer Run': [600, 'Score'], 'Road Race': [2000, 'Metres driven'],
    'Snowball Fight': [2, 'Elves left standing', 'Two players: the winning team needs this many elves left standing. Beating the computer always counts.']
};
Object.keys(ENDSHOW_GOOD).forEach(function (g) {
    var d = ENDSHOW_GOOD[g];
    ARCADE_GAMES[g].options = ARCADE_GAMES[g].options.concat([
        { name: 'End Show', label: 'End show', type: 'select', def: '1',
          choices: [['1', 'After a good game'], ['2', 'After every game'], ['0', 'Never']],
          hint: 'About 20 seconds of fireworks, the score, a little story and credits. A new best score always counts as good. Any button skips it.' },
        { name: 'Good Game', label: 'Good game', type: 'number', def: d[0], min: 0, max: 99999,
          hint: d[2] || (d[1] + ' that counts as a good game.') }]);
});

// The running effect's name, as FPP reports it, in words.
var ARCADE_EFFECTS = {
    KinectBlit: 'showing the Kinect picture', ArcadeTitle: 'showing a game title', Clear: 'clearing',
    ArcadeDemo: 'playing a demo', ArcadeNotice: 'showing a message (closed)',
    OrbPop: 'playing Orb Pop', ShapeFit: 'playing Shape Fit', AsteroidOrbit: 'playing Asteroid Orbit',
    MazeChase: 'playing Maze Chase', BarrelClimb: 'playing Barrel Climb', StarDefenders: 'playing Star Defenders',
    LightMemory: 'playing Light Memory', StickBridge: 'playing Stick Bridge',
    SkyJump: 'playing Sky Jump', ReindeerRun: 'playing Reindeer Run', RoadRace: 'playing Road Race',
    SnowballFight: 'playing Snowball Fight'
};

function arcadeEsc(s) { return $('<div>').text(String(s)).html(); }
function arcadeOpt(g, name) {
    var o = (g.options || []).filter(function (x) { return x.name === name; });
    return o.length ? o[0].value : undefined;
}

// Every game gets every option its form shows, filled from the saved value or
// the default. Options the form doesn't know are kept as they were.
function arcadeNormalise(g) {
    var def = ARCADE_GAMES[g.game];
    g.options = g.options || [];
    if (!def) {
        return g;
    }
    def.options.forEach(function (o) {
        if (arcadeOpt(g, o.name) === undefined) {
            g.options.push({ name: o.name, value: String(o.def) });
        }
    });
    if (!g.overlay) g.overlay = 'Overwrite';
    return g;
}

function arcadeSetDirty(d) { $('#arcadeDirty').toggle(d); }

function arcadeShowSound() {
    var s = arcadeConfig.sound;
    $('#sndEnabled').prop('checked', !!s.enabled);
    if (!$('#sndDevice option').filter(function () { return this.value === s.device; }).length) {
        // A card that isn't plugged in just now: keep it, so saving doesn't lose it.
        $('#sndDevice').append($('<option>').val(s.device).text(s.device + ' (not found)'));
    }
    $('#sndDevice').val(s.device);
    $('#sndVolume').val(s.volume);
    $('#sndHost').val(s.streamHost);
    $('#sndPort').val(s.streamPort);
    $('#sndLate').val(s.lateMs);
    $('#arcadeSound tr').not(':first').toggle(!!s.enabled);
}
$('#arcadeSound').on('change input', 'input, select', function () {
    var s = arcadeConfig.sound;
    s.enabled = $('#sndEnabled').is(':checked');
    s.device = $('#sndDevice').val();
    s.volume = parseInt($('#sndVolume').val(), 10) || 0;
    s.streamHost = $.trim($('#sndHost').val());
    s.streamPort = parseInt($('#sndPort').val(), 10) || 5570;
    var late = parseInt($('#sndLate').val(), 10);
    s.lateMs = isNaN(late) ? 150 : Math.max(0, Math.min(5000, late));
    $('#arcadeSound tr').not(':first').toggle(s.enabled);
    arcadeSetDirty(true);
});

$('#arcadePedestals').on('change input', 'input', function () {
    arcadeConfig.pedestals.peers = $.trim($('#pedPeers').val());
    arcadeConfig.pedestals.tapButton = Math.max(0, Math.min(31, parseInt($('#pedTapButton').val(), 10) || 0));
    arcadeSetDirty(true);
});

// Which of this player's controllers is which pedestal, this player's own
// pedestals (from their speakers), and the other players as looked up.
function arcadeRefreshPedestals() {
    $.when($.get('api/plugin-apis/arcade/pedestals'), $.get('api/plugin-apis/arcade/controllers')).done(function (p, c) {
        p = p[0]; c = c[0] || [];
        var h = '';
        if (typeof p === 'string') { try { p = JSON.parse(p); } catch (e) { p = {}; } }
        if (typeof c === 'string') { try { c = JSON.parse(c); } catch (e) { c = []; } }
        h += '<div><b>This player\'s pedestals:</b> ' + ((p.mine || []).length ? p.mine.map(function (m) {
            return arcadeEsc(m.pedestal + ' plays ' + m.model) + (m.secondsAgo > 15 ? ' (speaker not heard for ' + m.secondsAgo + ' s)' : '');
        }).join(', ') : 'none (no speaker with a pedestal number has said hello)') + '</div>';
        h += '<div><b>Controllers here:</b> ' + (c.length ? c.map(function (j) {
            return arcadeEsc(j.name) + ': ' + (!j.pedestal ? 'no taps, plays as mapped'
                : j.plays ? 'pedestal ' + j.pedestal + ', plays ' + arcadeEsc(j.plays)
                : 'pedestal ' + j.pedestal + ', another player\'s: its buttons go there');
        }).join('; ') : 'none') + '</div>';
        h += '<div><b>Other players:</b> ' + ((p.peers || []).length ? p.peers.map(arcadeEsc).join(', ') : 'none listed') + '</div>';
        $('#pedNow').html(h);
    }).fail(function () { $('#pedNow').text('Not available (the plugin may need updating on this player).'); });
}

$('#arcadeDemos').on('change input', 'input, select', function () {
    arcadeConfig.demos.idle = Math.max(0, parseInt($('#demoIdle').val(), 10) || 0);
    arcadeConfig.demos.between = Math.max(0, parseInt($('#demoBetween').val(), 10) || 0);
    arcadeConfig.demos.length = Math.max(10, Math.min(600, parseInt($('#demoLength').val(), 10) || 60));
    arcadeConfig.demos.when = $('#demoWhen').val();
    arcadeConfig.demos.from = $('#demoFrom').val() || '16:00';
    arcadeConfig.demos.to = $('#demoTo').val() || '23:00';
    arcadeConfig.demos.showHost = $.trim($('#demoShowHost').val());
    arcadeConfig.demos.needController = $('#demoNeedController').is(':checked');
    arcadeShowDemoWhen();
    arcadeSetDirty(true);
});
function arcadeShowDemoWhen() {
    $('#demoTimes').toggle(arcadeConfig.demos.when === 'times');
    $('#demoShow').toggle(arcadeConfig.demos.when === 'show');
}

$('#showTheme').on('change', function () {
    arcadeConfig.shows.theme = $(this).val();
    arcadeSetDirty(true);
});

function arcadeModelNames() {
    var names = arcadeModels.slice();
    arcadeConfig.games.forEach(function (g) {
        if (names.indexOf(g.model) < 0) names.push(g.model);   // a model that no longer exists still shows
    });
    return names;
}

function arcadeRender() {
    var html = '';
    arcadeModelNames().forEach(function (model) {
        var list = [];
        arcadeConfig.games.forEach(function (g, i) { if (g.model === model) list.push(i); });
        if (!list.length) return;
        var missing = arcadeModels.indexOf(model) < 0;
        html += '<h3>' + arcadeEsc(model) + '<span class="count">' + list.length + (list.length === 1 ? ' game' : ' games') + '</span></h3>';
        if (missing) html += '<div class="modelHint" style="color:#d9534f">This model isn\'t in FPP\'s overlay models any more.</div>';
        html += '<div class="modelHint demoBar" data-model="' + arcadeEsc(model) + '"></div>';
        var n = 0;
        list.forEach(function (i, k) {
            var g = arcadeConfig.games[i];
            var def = ARCADE_GAMES[g.game];
            if (g.enabled) n++;
            html += '<div class="game' + (g.enabled ? '' : ' off') + '" data-i="' + i + '">';
            html += '<div class="gameHead">';
            html += '<span class="gameNum" title="Its number for FPP Arcade Select Game">' + (g.enabled ? n : '–') + '</span>';
            html += '<span class="gameName">' + arcadeEsc(g.game) + '</span>';
            html += '<label><input type="checkbox" class="gEnabled"' + (g.enabled ? ' checked' : '') + '> Enabled</label>';
            html += '<label>Overlay <select class="gOverlay">' +
                    ['Overwrite', 'Transparent'].map(function (o) {
                        return '<option' + (g.overlay === o ? ' selected' : '') + '>' + o + '</option>';
                    }).join('') + '</select></label>';
            if (g.overlay === 'Transparent') {
                html += '<label title="How bright the sequence behind the game is while it plays: 100 leaves it as it is">Sequence ' +
                        '<input type="number" class="gSeq" min="0" max="100" style="width:4.5em" value="' +
                        (g.sequenceBrightness === undefined ? 100 : g.sequenceBrightness) + '"> %</label>';
            }
            html += '<span class="gDemo"></span>';
            html += '<span class="spacer"></span>';
            html += '<button type="button" class="buttons gPlay" title="Save first, then start it on the wall"><i class="fas fa-play"></i> Play</button>';
            html += '<button type="button" class="buttons gUp" title="Move up"' + (k === 0 ? ' disabled' : '') + '><i class="fas fa-chevron-up"></i></button>';
            html += '<button type="button" class="buttons gDown" title="Move down"' + (k === list.length - 1 ? ' disabled' : '') + '><i class="fas fa-chevron-down"></i></button>';
            html += '<button type="button" class="buttons gDelete" title="Remove"><i class="fas fa-trash"></i></button>';
            html += '</div><div class="gameBody">';
            if (def) {
                html += '<div class="gameAbout">' + arcadeEsc(def.about) + '</div>';
                html += '<div class="gameControls">' + def.controls.map(function (c) { return '<span>' + arcadeEsc(c) + '</span>'; }).join('') + '</div>';
                if (def.options.length) {
                    html += '<table class="opts">';
                    def.options.forEach(function (o) {
                        var v = arcadeOpt(g, o.name);
                        html += '<tr><td>' + arcadeEsc(o.label) + '</td><td>';
                        if (o.type === 'select') {
                            html += '<select class="gOpt" data-name="' + arcadeEsc(o.name) + '">' + o.choices.map(function (c) {
                                return '<option value="' + arcadeEsc(c[0]) + '"' + (String(v) === String(c[0]) ? ' selected' : '') + '>' + arcadeEsc(c[1]) + '</option>';
                            }).join('') + '</select>';
                        } else if (o.type === 'text') {
                            html += '<input type="text" class="gOpt" data-name="' + arcadeEsc(o.name) + '" value="' +
                                    arcadeEsc(v).replace(/"/g, '&quot;') + '">';
                        } else {
                            html += '<input type="number" class="gOpt" data-name="' + arcadeEsc(o.name) + '" value="' + arcadeEsc(v) + '"' +
                                    ' min="' + o.min + '" max="' + o.max + '" step="' + (o.step || 1) + '">';
                        }
                        if (o.hint) html += '<div class="hint">' + arcadeEsc(o.hint) + '</div>';
                        html += '</td></tr>';
                    });
                    html += '</table>';
                } else {
                    html += '<div class="noOpts">No settings.</div>';
                }
            } else {
                html += '<div class="noOpts">This version of the plugin doesn\'t know this game; it is kept as it is.</div>';
            }
            html += '</div></div>';
        });
    });
    if (!arcadeConfig.games.length) {
        html = '<h3>No games yet</h3><div class="hint">Add one below.</div>';
    }
    $('#arcadeModels').html(html);
    Object.keys(arcadeDemoInfo).forEach(arcadeShowDemos);
}

// Open and closed (see ArcadeHours.h in the plugin).
function arcadeClock(t) {
    return new Date(t * 1000).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' });
}
function arcadeRefreshHours() {
    $.getJSON('api/plugin-apis/arcade/hours').done(function (d) {
        var html = '';
        Object.keys(d.models || {}).forEach(function (m) {
            var x = d.models[m], what;
            if (x.state === 'finishing') what = 'closing: a game being played may finish, until ' + arcadeClock(x.until);
            else if (x.state === 'thanks') what = 'closed: showing ' + x.message + ' until ' + arcadeClock(x.until);
            else if (x.state === 'closed') what = 'closed since ' + arcadeClock(x.since);
            else what = 'open';
            html += '<div><b>' + arcadeEsc(m) + '</b> ' + arcadeEsc(what) + '</div>';
        });
        $('#hoursNow').html(html || 'No games are set up yet.');
    }).fail(function () { $('#hoursNow').text('Not answering (is fppd running?)'); });
}
function arcadeHoursRun(command, args) {
    $.ajax({ url: 'api/command', type: 'POST', contentType: 'application/json',
             data: JSON.stringify({ command: command, args: args }) })
     .always(function () { setTimeout(arcadeRefreshHours, 500); });
}

// Demos (see ArcadeDemo.h in the plugin), through api/plugin-apis/arcade/demos.
function arcadeTime(s) { s = Math.round(s); return Math.floor(s / 60) + ':' + ('0' + (s % 60)).slice(-2); }
function arcadeDemoApi(model, what, game) {
    var url = 'api/plugin-apis/arcade/demos?model=' + encodeURIComponent(model);
    if (what) url += '&do=' + what + (game ? '&game=' + encodeURIComponent(game) : '');
    return what ? $.post(url) : $.get(url);
}
function arcadeRefreshDemos() {
    arcadeModelNames().forEach(function (model) {
        if (!arcadeConfig.games.some(function (g) { return g.model === model; })) return;
        arcadeDemoApi(model).done(function (d) {
            arcadeDemoInfo[model] = d;
            arcadeShowDemos(model);
        });
    });
}
function arcadeShowDemos(model) {
    var d = arcadeDemoInfo[model];
    if (!d) return;
    if (d.why) {   // the saved settings, as the player sees them now, each model on a line
        var now = Object.keys(arcadeDemoInfo).sort().filter(function (m) { return arcadeDemoInfo[m].why; });
        $('#demoNow').html(now.map(function (m) {
            var x = arcadeDemoInfo[m];
            return '<div><b>Now' + (now.length > 1 ? ', ' + arcadeEsc(m) : '') + ':</b> ' +
                   (x.allowed ? 'demos may play' : 'no demos') + ' - ' + arcadeEsc(x.why) + '</div>';
        }).join(''));
    }
    var bar = $('#arcadeModels .demoBar').filter(function () { return $(this).attr('data-model') === model; });
    if (d.last && d.last.game) {
        bar.html('Last game: <b>' + arcadeEsc(d.last.game) + '</b>, ' + arcadeTime(d.last.seconds) +
                 ' <button type="button" class="buttons dSave" title="Keep it as this game\'s demo on ' + arcadeEsc(model) +
                 ', replacing any it had">Save as its demo</button>');
    } else {
        bar.text('Play a game here, then save it as that game\'s demo.');
    }
    $('#arcadeModels .game').each(function () {
        var g = arcadeConfig.games[$(this).data('i')];
        if (!g || g.model !== model) return;
        var dm = (d.demos || []).filter(function (x) { return x.game === g.game; })[0];
        var html = '';
        if (dm) {
            html = 'Demo ' + arcadeTime(dm.seconds) +
                   ' <button type="button" class="buttons dPlay" title="Play it on the wall now"><i class="fas fa-film"></i></button>' +
                   ' <button type="button" class="buttons dDelete" title="Delete this demo"><i class="fas fa-times"></i></button>';
        } else if (ARCADE_NO_DEMO.indexOf(g.game) < 0) {
            html = '<span style="opacity:0.6">No demo</span>';
        }
        $(this).find('.gDemo').html(html);
    });
}
$('#arcadeModels').on('click', '.dSave', function () {
    var model = $(this).closest('.demoBar').attr('data-model');
    arcadeDemoApi(model, 'save').done(function () {
        $.jGrowl('Saved as its demo', { themeState: 'success' });
    }).fail(function (x) {
        $('#arcadeError').text(x.responseText || 'Couldn\'t save the demo.');
    }).always(arcadeRefreshDemos);
}).on('click', '.dPlay', function () {
    var g = arcadeConfig.games[arcadeIndex(this)];
    arcadeDemoApi(g.model, 'play', g.game).fail(function (x) {
        $('#arcadeError').text(x.responseText || 'Couldn\'t play the demo.');
    }).always(function () { setTimeout(arcadeRefresh, 500); });
}).on('click', '.dDelete', function () {
    var g = arcadeConfig.games[arcadeIndex(this)];
    if (!confirm('Delete the ' + g.game + ' demo on ' + g.model + '?')) return;
    arcadeDemoApi(g.model, 'delete', g.game).always(arcadeRefreshDemos);
});

// The cards' row number in arcadeConfig.games.
function arcadeIndex(el) { return parseInt($(el).closest('.game').data('i'), 10); }

// Move a game past the next one on the same model.
function arcadeMove(i, dir) {
    var games = arcadeConfig.games, model = games[i].model, j = i + dir;
    while (j >= 0 && j < games.length && games[j].model !== model) j += dir;
    if (j < 0 || j >= games.length) return;
    var t = games[i]; games[i] = games[j]; games[j] = t;
    arcadeSetDirty(true);
    arcadeRender();
}

$('#arcadeModels').on('change', '.gEnabled', function () {
    arcadeConfig.games[arcadeIndex(this)].enabled = this.checked;
    arcadeSetDirty(true);
    arcadeRender();
}).on('change', '.gOverlay', function () {
    arcadeConfig.games[arcadeIndex(this)].overlay = $(this).val();
    arcadeSetDirty(true);
    arcadeRender();   // shows or hides its Sequence brightness
}).on('change input', '.gSeq', function () {
    var v = parseInt($(this).val(), 10);
    arcadeConfig.games[arcadeIndex(this)].sequenceBrightness = isNaN(v) ? 100 : Math.max(0, Math.min(100, v));
    arcadeSetDirty(true);
}).on('change input', '.gOpt', function () {
    var g = arcadeConfig.games[arcadeIndex(this)], name = $(this).data('name'), v = String($(this).val());
    var o = g.options.filter(function (x) { return x.name === name; });
    if (o.length) o[0].value = v; else g.options.push({ name: name, value: v });
    arcadeSetDirty(true);
}).on('click', '.gUp', function () { arcadeMove(arcadeIndex(this), -1); })
  .on('click', '.gDown', function () { arcadeMove(arcadeIndex(this), 1); })
  .on('click', '.gDelete', function () {
    var i = arcadeIndex(this);
    if (!confirm('Remove ' + arcadeConfig.games[i].game + ' from ' + arcadeConfig.games[i].model + '?')) return;
    arcadeConfig.games.splice(i, 1);
    arcadeSetDirty(true);
    arcadeRender();
}).on('click', '.gPlay', function () {
    if ($('#arcadeDirty').is(':visible')) {
        $('#arcadeError').text('Save first, so the wall has your changes.');
        return;
    }
    var g = arcadeConfig.games[arcadeIndex(this)];
    var n = parseInt($(this).closest('.gameHead').find('.gameNum').text(), 10);
    if (!g.enabled || !n) return;
    // Pick it, then press Start - the same as a player would.
    arcadeCommand('FPP Arcade Select Game', [String(n), g.model]).then(function () {
        return arcadeCommand('FPP Arcade Button', ['Start - Pressed', g.model]);
    }).always(function () {
        setTimeout(arcadeRefresh, 500);
        setTimeout(arcadeRefresh, 1500);
    });
});

function arcadeCommand(command, args) {
    return $.get('api/command/' + [command].concat(args).map(encodeURIComponent).join('/'))
        .fail(function () { $('#arcadeError').text('FPP did not respond to ' + command + '.'); });
}

function arcadeValidate() {
    var bad = '';
    arcadeConfig.games.forEach(function (g) {
        var def = ARCADE_GAMES[g.game];
        if (!def) return;
        def.options.forEach(function (o) {
            if (o.type !== 'number' || bad) return;
            var v = parseFloat(arcadeOpt(g, o.name));
            if (isNaN(v) || v < o.min || v > o.max) {
                bad = g.game + ' on ' + g.model + ': ' + o.label + ' must be between ' + o.min + ' and ' + o.max + '.';
            }
        });
    });
    return bad;
}

function arcadeSave() {
    var bad = arcadeValidate();
    $('#arcadeError').text(bad);
    if (bad) return;
    $.ajax({
        type: 'POST', url: 'api/configfile/plugin.fpp-arcade.json', contentType: 'application/json',
        data: JSON.stringify(arcadeConfig, null, 2), processData: false
    }).done(function () {
        arcadeSetDirty(false);
        $.jGrowl('Arcade games saved and loaded', { themeState: 'success' });
        setTimeout(arcadeRefresh, 600);
    }).fail(function () {
        $('#arcadeError').text('Could not save the settings.');
    });
}

function arcadeAdd() {
    var game = $('#arcadeAddGame').val(), model = $('#arcadeAddModel').val();
    if (!game || !model) return;
    arcadeConfig.games.push(arcadeNormalise({ enabled: true, game: game, model: model,
        overlay: game === 'Orb Pop' ? 'Transparent' : 'Overwrite', options: [] }));
    arcadeSetDirty(true);
    arcadeRender();
    $('html, body').animate({ scrollTop: $('#arcadeModels .game').last().offset().top - 80 }, 300);
}

// Controller speakers: a card each, built when it first appears so the
// sliders aren't redrawn under a finger; the 3-second refresh only adds,
// removes and updates the line under its name. Everything goes through FPP
// (api/plugin-apis/arcade/speaker), which reaches the speakers wherever this
// page is opened from.
function arcadeSpeakerApi(ip, what, data, post) {
    var url = 'api/plugin-apis/arcade/speaker?ip=' + encodeURIComponent(ip) + '&do=' + what;
    return post ? $.post(url, data) : $.get(url, data);
}
function arcadeSpeakerCard(s) {
    var h = '<div class="spk" data-ip="' + arcadeEsc(s.ip) + '">';
    h += '<div class="spkHead"><b class="spkName"></b><span class="spkInfo"></span><span class="spacer"></span>';
    h += '<button type="button" class="buttons spkTest">Test</button>';
    h += '<button type="button" class="buttons spkSync">Fetch sounds</button>';
    h += '<button type="button" class="buttons spkMore">Settings</button>';
    h += '<a class="spkPage" target="_blank" title="Its own page, if this computer can reach it">page</a></div>';
    h += '<div class="spkRow"><label>Game volume <input type="range" class="spkVol" min="0" max="100"> <span class="spkVolV"></span></label>';
    h += '<label>Show music <input type="range" class="spkShowVol" min="0" max="100"> <span class="spkShowVolV"></span></label>';
    h += '<span class="spkMsg"></span></div>';
    h += '<div class="spkSet" style="display:none"><div class="spkRow">';
    h += '<label>Name <input type="text" class="spkSetName" style="width:180px"></label>';
    h += '<label>Plays for <select class="spkSetModel"></select></label>';
    h += '<label class="spkPedOnly">Pedestal <input type="number" class="spkSetPed" min="0" max="9" style="width:60px"></label></div><div class="spkRow">';
    h += '<label><input type="checkbox" class="spkSetShow"> Play the show\'s music</label>';
    h += '<label><input type="checkbox" class="spkSetLed"> Keep the status light on</label>';
    h += '<label>Music timing <input type="number" class="spkSetOffset" min="-2000" max="2000" step="10" style="width:80px"> ms</label>';
    h += '<label class="spkLateOnly">Skip sounds later than <input type="number" class="spkSetLate" min="0" max="5000" step="10" style="width:80px"> ms</label>';
    h += '<button type="button" class="buttons spkSave">Save and restart it</button></div>';
    h += '<div class="hint">Saving restarts the speaker (a few seconds). Its Wi-Fi and FPP address are kept; change those on its own page.';
    h += '<span class="spkLateOnly"> Skip sounds later than, left blank, follows <i>Late sounds</i> above.</span></div></div>';
    return $(h + '</div>');
}
// Fills a card from the speaker's /status.
function arcadeSpeakerStatus(card) {
    return arcadeSpeakerApi(card.data('ip'), 'status').done(function (st) {
        if (typeof st === 'string') {
            try { st = JSON.parse(st); } catch (e) { return; }
        }
        card.data('status', st);
        if (!card.find('.spkVol').is(':active')) {
            card.find('.spkVol').val(st.volume);
            card.find('.spkVolV').text(st.volume + '%');
        }
        if (!card.find('.spkShowVol').is(':active')) {
            card.find('.spkShowVol').val(st.showVolume);
            card.find('.spkShowVolV').text(st.showVolume + '%');
        }
        card.find('.spkShowVol').closest('label').toggle(!!st.show);
        if (!card.find('.spkSet').is(':visible')) {
            card.find('.spkSetName').val(st.name);
            var sel = card.find('.spkSetModel').empty();
            var models = arcadeModels.slice();
            if (st.model && models.indexOf(st.model) < 0) models.unshift(st.model);
            models.forEach(function (m) { sel.append($('<option>').text(m).prop('selected', m === st.model)); });
            card.find('.spkSetShow').prop('checked', !!st.show);
            card.find('.spkSetLed').prop('checked', !!st.ledAlways);
            card.find('.spkSetOffset').val(st.showOffset || 0);
            // Firmware 1.8 and later; blank follows the setting above.
            card.find('.spkLateOnly').toggle(st.lateMs !== undefined);
            // Firmware 1.9 and later: the pedestal number it taps (see Pedestals above).
            card.find('.spkPedOnly').toggle(st.pedestal !== undefined);
            card.find('.spkSetPed').val(st.pedestal || 0);
            card.find('.spkSetLate').val(st.lateMs >= 0 ? st.lateMs : '')
                .attr('placeholder', arcadeConfig.sound.lateMs);
        }
        card.data('detail', ', ' + (st.sounds || 0) + ' sounds, signal ' + st.rssi + ' dBm' +
            (st.state && st.state !== 'ready' ? ', ' + st.state : '') + (st.fault ? ', ' + st.fault : ''));
    });
}
function arcadeRefreshSpeakers() {
    $.get('api/plugin-apis/arcade/speakers').done(function (list) {
        var box = $('#sndSpeakers');
        if (!list || !list.length) {
            box.text('None heard from.');
            return;
        }
        if (!box.find('.spk').length) box.empty();
        var ips = list.map(function (s) { return s.ip; });
        box.find('.spk').each(function () {
            if (ips.indexOf($(this).data('ip')) < 0) $(this).remove();
        });
        list.forEach(function (s) {
            var card = box.find('.spk').filter(function () { return $(this).data('ip') === s.ip; });
            if (!card.length) {
                card = arcadeSpeakerCard(s).appendTo(box);
                card.find('.spkPage').attr('href', 'http://' + s.ip + '/');
                arcadeSpeakerStatus(card);
            }
            card.find('.spkName').text(s.name || s.ip);
            card.find('.spkInfo').text(s.model + (s.pedestal ? ', pedestal ' + s.pedestal : '') + ', ' + s.ip +
                ', firmware ' + s.firmware + (card.data('detail') || ''));
            // The hello carries the volume: keep up with changes made elsewhere.
            if (!card.find('.spkVol').is(':active') && !card.data('busy')) {
                card.find('.spkVol').val(s.volume);
                card.find('.spkVolV').text(s.volume + '%');
            }
        });
    }).fail(function () { $('#sndSpeakers').text('Not available.'); });
}
function arcadeSpeakerOf(el) { return $(el).closest('.spk'); }
function arcadeSpeakerSay(card, text) {
    card.find('.spkMsg').text(text);
    clearTimeout(card.data('msgTimer'));
    card.data('msgTimer', setTimeout(function () { card.find('.spkMsg').text(''); }, 5000));
}
$('#sndSpeakers').on('input change', '.spkVol, .spkShowVol', function (e) {
    // Heard straight away while sliding; saved on the speaker when let go.
    var card = arcadeSpeakerOf(this), show = $(this).hasClass('spkShowVol'), v = $(this).val();
    $(this).siblings('span').text(v + '%');
    var data = show ? { show: v } : { v: v };
    if (e.type === 'change') data.save = 1;
    card.data('busy', true);
    arcadeSpeakerApi(card.data('ip'), 'volume', data).always(function () { card.data('busy', false); })
        .fail(function () { arcadeSpeakerSay(card, 'It didn\'t answer.'); });
}).on('click', '.spkTest', function () {
    var card = arcadeSpeakerOf(this);
    arcadeSpeakerApi(card.data('ip'), 'test').done(function () { arcadeSpeakerSay(card, 'Beep.'); })
        .fail(function () { arcadeSpeakerSay(card, 'It didn\'t answer.'); });
}).on('click', '.spkSync', function () {
    var card = arcadeSpeakerOf(this);
    arcadeSpeakerSay(card, 'Fetching...');
    arcadeSpeakerApi(card.data('ip'), 'sync').done(function (t) { arcadeSpeakerSay(card, t || 'Done.'); arcadeSpeakerStatus(card); })
        .fail(function () { arcadeSpeakerSay(card, 'It didn\'t answer.'); });
}).on('click', '.spkMore', function () {
    var card = arcadeSpeakerOf(this);
    arcadeSpeakerStatus(card).always(function () { card.find('.spkSet').toggle(); });
}).on('click', '.spkSave', function () {
    var card = arcadeSpeakerOf(this);
    var data = { name: card.find('.spkSetName').val(), model: card.find('.spkSetModel').val(),
                 showOffset: card.find('.spkSetOffset').val() };
    if (card.find('.spkLateOnly').is(':visible')) data.lateMs = $.trim(card.find('.spkSetLate').val()) || -1;
    if (card.find('.spkPedOnly').is(':visible')) data.pedestal = Math.max(0, Math.min(9, parseInt(card.find('.spkSetPed').val(), 10) || 0));
    if (card.find('.spkSetShow').is(':checked')) data.show = 'on';
    if (card.find('.spkSetLed').is(':checked')) data.ledAlways = 'on';
    arcadeSpeakerApi(card.data('ip'), 'save', data, true).done(function () {
        arcadeSpeakerSay(card, 'Saved; it\'s restarting.');
        card.find('.spkSet').hide();
        setTimeout(function () { arcadeSpeakerStatus(card); }, 8000);
    }).fail(function () { arcadeSpeakerSay(card, 'It didn\'t answer.'); });
});

// What each model is doing right now.
function arcadeRefresh() {
    arcadeRefreshSpeakers();
    arcadeRefreshPedestals();
    arcadeRefreshDemos();
    arcadeRefreshHours();
    var names = arcadeModelNames().filter(function (m) {
        return arcadeConfig.games.some(function (g) { return g.model === m; });
    });
    if (!names.length) {
        $('#arcadeStatus').text('No games are set up yet.');
        return;
    }
    $.when.apply($, names.map(function (m) {
        return $.get('api/overlays/model/' + encodeURIComponent(m)).then(function (d) { return d; }, function () { return $.Deferred().resolve(null); });
    })).done(function () {
        var results = names.length === 1 ? [arguments[0]] : Array.prototype.slice.call(arguments);
        var html = '';
        names.forEach(function (m, k) {
            var d = results[k], what;
            if (!d || typeof d !== 'object') what = 'not found';
            else if (d.effectRunning && d.effectName) what = ARCADE_EFFECTS[d.effectName] || ('playing ' + d.effectName);
            else what = d.isActive ? 'on, nothing running' : 'off';
            html += '<div><b>' + arcadeEsc(m) + '</b>' + arcadeEsc(what) + '</div>';
        });
        $('#arcadeStatus').html(html);
    });
}

$.get('api/models').done(function (data) {
    arcadeModels = (data || []).map(function (m) { return m.Name; });
}).always(function () {
    arcadeConfig.games.forEach(arcadeNormalise);
    $('#arcadeAddGame').html(Object.keys(ARCADE_GAMES).filter(function (g) {
        return ARCADE_HAS_KINECT || ARCADE_KINECT_GAMES.indexOf(g) < 0;
    }).map(function (g) { return '<option>' + arcadeEsc(g) + '</option>'; }).join(''));
    $('#arcadeKinectHint').toggle(!ARCADE_HAS_KINECT);
    $('#arcadeAddModel').html(arcadeModels.map(function (m) { return '<option>' + arcadeEsc(m) + '</option>'; }).join(''));
    arcadeRender();
    arcadeShowSound();
    $('#showTheme').val(arcadeConfig.shows.theme);
    $('#demoIdle').val(arcadeConfig.demos.idle);
    $('#demoBetween').val(arcadeConfig.demos.between);
    $('#demoLength').val(arcadeConfig.demos.length);
    $('#demoWhen').val(arcadeConfig.demos.when);
    $('#demoFrom').val(arcadeConfig.demos.from);
    $('#demoTo').val(arcadeConfig.demos.to);
    $('#demoShowHost').val(arcadeConfig.demos.showHost);
    $('#demoNeedController').prop('checked', !!arcadeConfig.demos.needController);
    arcadeShowDemoWhen();
    $('#pedPeers').val(arcadeConfig.pedestals.peers);
    $('#arcadePedestalsBox').prop('open', !!arcadeConfig.pedestals.peers);
    $('#pedTapButton').val(arcadeConfig.pedestals.tapButton);
    arcadeRefresh();
    setInterval(arcadeRefresh, 3000);
});

window.addEventListener('beforeunload', function (e) {
    if ($('#arcadeDirty').is(':visible')) { e.preventDefault(); e.returnValue = ''; }
});
</script>
