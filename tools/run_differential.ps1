param(
    [string]$Ghidra = 'C:\Program Files\Ghidra',
    [string]$Java = 'C:\Program Files\Amazon Corretto\jdk-27.0.1.0.3\bin\java.exe',
    [switch]$Tasks,
    [switch]$Dispatch,
    [switch]$Coroutines,
    [switch]$TaskCalls,
    [switch]$CallABI,
    [switch]$Startup,
    [switch]$VideoStartup,
    [switch]$PaletteStartup,
    [switch]$Decimal,
    [switch]$DecimalStartup,
    [switch]$Inputs,
    [switch]$Eeprom,
    [switch]$EepromReplay,
    [switch]$Settings,
    [switch]$SettingsStartup,
    [switch]$Bootstrap,
    [switch]$Presentation,
    [switch]$Handoff,
    [switch]$Scene,
    [switch]$Indexed,
    [switch]$Records,
    [switch]$Roll,
    [switch]$Panels,
    [switch]$MotionMame,
    [switch]$FinaleMame,
    [switch]$PlayerWindow,
    [switch]$PlayerChain,
    [switch]$PlayerFrame,
    [switch]$IrqBody,
    [switch]$AuxTasks,
    [switch]$AuxCycles,
    [switch]$TaskRound,
    [switch]$SchedulerStep,
    [switch]$SchedulerAutonomous,
    [switch]$PaletteLatch,
    [switch]$ObjectLatch,
    [switch]$FrameLatched,
    [switch]$Scroll,
    [switch]$Cells,
    [switch]$BgBanks,
    [switch]$Maps,
    [switch]$Vdp2Selector,
    [switch]$Player,
    [switch]$LiveSeed,
    [switch]$Present,
    [switch]$Cache,
    [switch]$Frame,
    [switch]$Sequence,
    [switch]$SequenceMame,
    [switch]$Sequence4Mame,
    [switch]$Walk,
    [switch]$WalkMame,
    [switch]$Render,
    [switch]$RenderMame,
    [switch]$Lists,
    [switch]$ListsMame,
    [switch]$Actor,
    [switch]$ActorMame,
    [switch]$Demo,
    [switch]$DemoMame,
    [switch]$Interlude,
    [switch]$InterludeMame,
    [switch]$Shared,
    [switch]$SharedMame,
    [switch]$Finale,
    [switch]$Motion,
    [switch]$World,
    [switch]$WorldMame,
    [switch]$PanelsMame,
    [switch]$RollMame,
    [switch]$RecordsMame,
    [switch]$StateMame,
    [switch]$Coin,
    [switch]$InputStartup,
    [string]$DecimalReference = '',
    [string]$InputReference = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$script = if ($Tasks) { 'PunisherTaskCompare.java' } else { 'PunisherCompareSH2.java' }
$resultName = if ($Tasks) { 'task_behavior.json' } else { 'behavior.json' }
if ($Dispatch) { $script = 'PunisherDispatchCompare.java'; $resultName = 'dispatch_behavior.json' }
if ($Coroutines) { $script = 'PunisherCoroutineTest.java'; $resultName = 'coroutine_behavior.json' }
if ($TaskCalls) { $script = 'PunisherTaskCallCompare.java'; $resultName = 'task_call_behavior.json' }
if ($CallABI) { $script = 'PunisherCallABICompare.java'; $resultName = 'call_abi_behavior.json' }
if ($Startup) { $script = 'PunisherStartupCompare.java'; $resultName = 'startup_behavior.json' }
if ($VideoStartup) { $script = 'PunisherVideoStartupCompare.java'; $resultName = 'video_startup_behavior.json' }
if ($PaletteStartup) { $script = 'PunisherPaletteStartupCompare.java'; $resultName = 'palette_startup_behavior.json' }
if ($Decimal) { $script = 'PunisherDecimalCompare.java'; $resultName = 'decimal_behavior.json' }
if ($DecimalStartup) { $script = 'PunisherDecimalStartupCompare.java'; $resultName = 'decimal_startup_behavior.json' }
if ($Inputs) { $script = 'PunisherInputCompare.java'; $resultName = 'input_behavior.json' }
if ($InputStartup) { $script = 'PunisherInputStartupCompare.java'; $resultName = 'input_startup_behavior.json' }
if ($Eeprom) { $script = 'PunisherEepromTest.java'; $resultName = 'eeprom_behavior.json' }
if ($EepromReplay) { $script = 'PunisherEepromCompare.java'; $resultName = 'eeprom_replay.json' }
if ($Settings) { $script = 'PunisherSettingsCompare.java'; $resultName = 'settings_replay.json' }
if ($SettingsStartup) { $script = 'PunisherSettingsStartupCompare.java'; $resultName = 'settings_startup_behavior.json' }
if ($Bootstrap) { $script = 'PunisherBootstrapCompare.java'; $resultName = 'bootstrap_behavior.json' }
if ($Presentation) { $script = 'PunisherPresentationCompare.java'; $resultName = 'presentation_behavior.json' }
if ($Handoff) { $script = 'PunisherHandoffCompare.java'; $resultName = 'handoff_behavior.json' }
if ($Scene) { $script = 'PunisherSceneCompare.java'; $resultName = 'scene_behavior.json' }
if ($Indexed) { $script = 'PunisherIndexedCompare.java'; $resultName = 'indexed_behavior.json' }
if ($Records) { $script = 'PunisherRecordsCompare.java'; $resultName = 'records_behavior.json' }
if ($Roll) { $script = 'PunisherRollCompare.java'; $resultName = 'roll_behavior.json' }
if ($Panels) { $script = 'PunisherPanelsCompare.java'; $resultName = 'panels_behavior.json' }
if ($World) { $script = 'PunisherWorldCompare.java'; $resultName = 'world_behavior.json' }
if ($Motion) { $script = 'PunisherMotionCompare.java'; $resultName = 'motion_behavior.json' }
if ($Finale) { $script = 'PunisherFinaleCompare.java'; $resultName = 'finale_behavior.json' }
if ($Shared) { $script = 'PunisherSharedCompare.java'; $resultName = 'shared_behavior.json' }
if ($Interlude) { $script = 'PunisherInterludeCompare.java'; $resultName = 'interlude_behavior.json' }
if ($Demo) { $script = 'PunisherDemoCompare.java'; $resultName = 'demo_behavior.json' }
if ($Actor) { $script = 'PunisherActorCompare.java'; $resultName = 'actor_behavior.json' }
if ($Lists) { $script = 'PunisherListsCompare.java'; $resultName = 'lists_behavior.json' }
if ($Render) { $script = 'PunisherRenderCompare.java'; $resultName = 'render_behavior.json' }
if ($Walk) { $script = 'PunisherWalkCompare.java'; $resultName = 'walk_behavior.json' }
if ($Sequence) { $script = 'PunisherSequenceCompare.java'; $resultName = 'sequence_behavior.json' }
if ($Cache) { $script = 'PunisherCacheCompare.java'; $resultName = 'cache_behavior.json' }
if ($Present) { $script = 'PunisherPresentCompare.java'; $resultName = 'present_behavior.json' }
if ($LiveSeed) { $script = 'PunisherLiveSeed.java'; $resultName = 'live_seed.json' }
if ($Player) { $script = 'PunisherPlayerCompare.java'; $resultName = 'player_behavior.json' }
if ($PlayerWindow) { $script = 'PunisherPlayerWindowCompare.java'; $resultName = 'player_window_behavior.json' }
if ($PlayerChain) { $script = 'PunisherPlayerChainCompare.java'; $resultName = 'player_chain_behavior.json' }
if ($PlayerFrame) { $script = 'PunisherPlayerFrameCompare.java'; $resultName = 'player_taskframe_behavior.json' }
if ($IrqBody) { $script = 'PunisherIrqBodyCompare.java'; $resultName = 'irq_body_behavior.json' }
if ($AuxTasks) { $script = 'PunisherAuxTaskCompare.java'; $resultName = 'aux_task_behavior.json' }
if ($AuxCycles) { $script = 'PunisherAuxCycleCompare.java'; $resultName = 'aux_cycle_behavior.json' }
if ($TaskRound) { $script = 'PunisherTaskRoundCompare.java'; $resultName = 'task_round_behavior.json' }
if ($SchedulerStep) { $script = 'PunisherSchedulerStepCompare.java'; $resultName = 'scheduler_step_behavior.json' }
if ($SchedulerAutonomous) { $script = 'PunisherSchedulerAutonomous.java'; $resultName = 'scheduler_autonomous_behavior.json' }
if ($PaletteLatch) { $script = 'PunisherPaletteLatchCompare.java'; $resultName = 'palette_latch_behavior.json' }
if ($ObjectLatch) { $script = 'PunisherObjectLatchCompare.java'; $resultName = 'object_latch_behavior.json' }
if ($FrameLatched) { $script = 'PunisherFrameLatchedCompare.java'; $resultName = 'frame_latched_behavior.json' }
if ($Scroll) { $script = 'PunisherScrollCompare.java'; $resultName = 'scroll_behavior.json' }
if ($Cells) { $script = 'PunisherCellsCompare.java'; $resultName = 'cells_behavior.json' }
if ($BgBanks) { $script = 'PunisherBgBanksCompare.java'; $resultName = 'bg_banks_behavior.json' }
if ($Maps) { $script = 'PunisherMapsCompare.java'; $resultName = 'maps_behavior.json' }
if ($Vdp2Selector) { $script = 'PunisherVdp2SelectorCompare.java'; $resultName = 'vdp2_selector_behavior.json' }
if ($Frame) { $script = 'PunisherFrameCompare.java'; $resultName = 'frame_behavior.json' }
if ($SequenceMame) { $script = 'PunisherSequenceMameCompare.java'; $resultName = 'sequence_mame_behavior.json' }
if ($Sequence4Mame) { $script = 'PunisherSequence4MameCompare.java'; $resultName = 'sequence4_mame_behavior.json' }
if ($WalkMame) { $script = 'PunisherWalkMameCompare.java'; $resultName = 'walk_mame_behavior.json' }
if ($RenderMame) { $script = 'PunisherRenderMameCompare.java'; $resultName = 'render_mame_behavior.json' }
if ($ListsMame) { $script = 'PunisherListsMameCompare.java'; $resultName = 'lists_mame_behavior.json' }
if ($ActorMame) { $script = 'PunisherActorMameCompare.java'; $resultName = 'actor_mame_behavior.json' }
if ($DemoMame) { $script = 'PunisherDemoMameCompare.java'; $resultName = 'demo_mame_behavior.json' }
if ($InterludeMame) { $script = 'PunisherInterludeMameCompare.java'; $resultName = 'interlude_mame_behavior.json' }
if ($SharedMame) { $script = 'PunisherSharedMameCompare.java'; $resultName = 'shared_mame_behavior.json' }
if ($FinaleMame) { $script = 'PunisherFinaleMameCompare.java'; $resultName = 'finale_mame_behavior.json' }
if ($MotionMame) { $script = 'PunisherMotionMameCompare.java'; $resultName = 'motion_mame_behavior.json' }
if ($WorldMame) { $script = 'PunisherWorldMameCompare.java'; $resultName = 'world_mame_behavior.json' }
if ($PanelsMame) { $script = 'PunisherPanelsMameCompare.java'; $resultName = 'panels_mame_behavior.json' }
if ($RollMame) { $script = 'PunisherRollMameCompare.java'; $resultName = 'roll_mame_behavior.json' }
if ($RecordsMame) { $script = 'PunisherRecordsMameCompare.java'; $resultName = 'records_mame_behavior.json' }
if ($StateMame) { $script = 'PunisherStateMameCompare.java'; $resultName = 'state_mame_behavior.json' }
if ($Coin) { $script = 'PunisherCoinCompare.java'; $resultName = 'coin_behavior.json' }
$arguments = @('-Xmx1G','-Djava.system.class.loader=ghidra.GhidraClassLoader',
    "-Dapplication.settingsdir=$root\work\ghidra-settings",
    "-Dapplication.cachedir=$root\work\ghidra-cache",'-cp',
    (Join-Path $Ghidra 'Ghidra\Framework\Utility\lib\Utility.jar'),
    'ghidra.Ghidra','ghidra.app.util.headless.AnalyzeHeadless',
    (Join-Path $root 'work\ghidra'),'punisher_world','-process','world.program.bin',
    '-noanalysis','-readOnly','-scriptPath',$PSScriptRoot,
    '-postScript',$script,$root)
if ($DecimalReference) {
    if (-not ($Decimal -or $DecimalStartup -or $InputStartup)) { throw 'DecimalReference requires a decimal-aware test.' }
    $arguments += (Resolve-Path -LiteralPath $DecimalReference).Path
}
if ($InputReference) {
    if (-not $Inputs -or $DecimalReference) { throw 'InputReference requires Inputs and cannot be combined with DecimalReference.' }
    $arguments += (Resolve-Path -LiteralPath $InputReference).Path
}
$arguments += @('-log',(Join-Path $root 'work\lift-test\differential.log'))
$result = Join-Path $root "work\lift-test\$resultName"
$started = Get-Date
& $Java @arguments
if ($LASTEXITCODE -ne 0) { throw "Ghidra returned $LASTEXITCODE" }
$file = Get-Item -LiteralPath $result
if ($file.LastWriteTime -lt $started) { throw 'El resultado no se ha regenerado.' }
$status = Get-Content -LiteralPath $result -Raw | ConvertFrom-Json
if (-not $status.passed) { throw 'La comparación ha fallado.' }
Write-Host "Comparación de la rutina: $($status.cases) casos correctos."
