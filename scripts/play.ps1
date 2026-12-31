# Start the game in House of the Dead (shooting) mode through Steam.
#   play.ps1                  front end, typing off
#   play.ps1 -Level 1         straight into a level (1-9)
param([ValidateRange(0, 9)][int]$Level = 0, [string[]]$Extra = @())
$worlds = @('', 'L1_Plantation_House', 'L2_Hospital', 'L3_Carnival', 'L4_Train', 'L5_Swamps',
            'L6_Prison', 'L7_Labs', 'L8_Strip_Club', 'L9_Factory')
if (Get-Process HOTD_NG -ErrorAction SilentlyContinue) { 'the game is already running'; exit 1 }
$steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam').SteamExe
$opts = @('-applaunch', '246580', 'typing:0', 'skip-intro')
if ($Level) { $opts += "worldname:$($worlds[$Level])", 'gamemodename:RunLevel' }
Start-Process $steam -ArgumentList ($opts + $Extra)
"started: $($opts + $Extra)"
