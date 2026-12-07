export const palettes={
 signal:{name:'Warm signal',body:'#e8e0d4',frame:'#38383a',foot:'#878179',accent:'#eb661e',grille:'#c4c1b1',servo:'#1c4ec4'},
 night:{name:'Night shift',body:'#414946',frame:'#252e2c',foot:'#575e56',accent:'#f47647',grille:'#687268',servo:'#263443'},
 sea:{name:'Sea glass',body:'#c1d0c0',frame:'#4b6056',foot:'#9bada0',accent:'#23776b',grille:'#a2b4a0',servo:'#3c5059'},
 bordeaux:{name:'Bordeaux',body:'#802139',frame:'#542431',foot:'#802139',accent:'#ddae86',grille:'#a24354',servo:'#2159a1'}
};
export function robotColour(name,palette='signal'){
 const p=palettes[palette]||palettes.signal;
 if(/^OLED_eye_/.test(name))return '#fff2d6';
 if(name==='OLED_screen'||name==='OLED_1in3_envelope'||name==='r02_mj_oled_screen')return '#0b0c0e';
 if(name==='r02_mj_torso_teal')return '#2ca89d';
 if(name==='r02_mj_torso_hardware')return '#bcc0c6';
 if(name==='r02_mj_torso_dial'||/^r02_mj_toe_/.test(name))return p.accent;
 if(/servos/.test(name)||/^[LR]_(hip_roll|hip_pitch|knee)$/.test(name))return p.servo;
 if(/^r02_mj_foot_/.test(name)||name.startsWith('07_'))return p.foot;
 if(/^r02_mj_(torso_charcoal|torso_dial_indicator|hip_|thigh_|shin_)/.test(name)||/^(03_|04_|05_|06_|15_)/.test(name)||name.endsWith('_stock_horn'))return p.frame;
 if(/envelope|battery/.test(name))return '#4c5750';
 return p.body;
}
