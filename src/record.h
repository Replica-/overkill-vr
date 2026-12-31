// Test runs only: films what one eye sees, with the game's sound, without showing or playing either.
#pragma once
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;

bool Recording();  // setting record=<ffmpeg.exe>
// The middle of the eye picture as 1920x1080, the in-game display on top; repeated or left out to keep 60 a second.
void RecordFrame(ID3D11Device *dev, ID3D11DeviceContext *ctx, ID3D11Texture2D *eye, ID3D11Texture2D *hud);
double RecordSeconds();
bool RecordBlink();  // once after a picture that was suddenly much darker or brighter  // since the first picture; negative before
