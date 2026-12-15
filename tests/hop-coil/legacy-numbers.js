// Annex B leading-zero forms in non-strict code.
console.log(08,09,00000008,0780,0799,07777778,0777,00001234,000000);
console.log(08.5, 09e3, 0019.25e-3);
console.log(012345670123456701,0777777777777777777,01234567012345670123456701234567);
console.log(0123456789012345678901234567890123,0789999999999999999);
try {eval('"use strict"; 08;');} catch(e) {console.log(e.name);}
try {eval('"use strict"; 07;');} catch(e) {console.log(e.name);}
