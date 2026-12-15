function zeros(x) {
 console.log(1 / x, Object.is(x,-0),Object.is(x,0));
}
zeros(-0);
zeros(-0.0);
zeros(0 * -1);
zeros(-0 * 1);
zeros(-0 + -0);
zeros(0 / -1);
zeros(0 % -1);
zeros(parseInt(-0.5));
