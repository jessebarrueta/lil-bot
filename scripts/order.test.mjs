import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {offerFor,paymentLinkParameters,verifyPaymentLink} from '../commerce/offer.mjs';
const root = new URL('../',import.meta.url);
const read = async path => JSON.parse(await readFile(new URL(path,root),'utf8'));
const materials = await read('commerce/materials.json');
const settings = await read('commerce/settings.json');
const confirmed = {...materials,status:'confirmed'};
const ready = {...settings,editionLimit:12,dispatchEstimate:'Ships within 4 weeks of payment.'};
const offer = offerFor(confirmed,ready);
const fixture = () => ({
  link:{id:'plink_example',url:'https://buy.stripe.com/example',livemode:true,active:true,metadata:{edition:'radio-01'},shipping_address_collection:{allowed_countries:['US']},restrictions:{completed_sessions:{limit:12}},shipping_options:[{shipping_rate:{type:'fixed_amount',fixed_amount:{amount:1500,currency:'usd'}}}],automatic_tax:{enabled:true},allow_promotion_codes:false,payment_method_types:['card','link']},
  items:{has_more:false,data:[{quantity:1,adjustable_quantity:{enabled:false},price:{unit_amount:17500,currency:'usd',type:'one_time'}}]}
});
test('price includes all materials, rounds up, and adds shipping once',()=>{
  const current = offerFor(materials,settings);
  assert.equal(current.materialsCents,7000);
  assert.equal(current.priceCents,17500);
  assert.equal(current.totalCents,19000);
  const changed = structuredClone(materials);changed.items[0].unitCents += 1;
  assert.equal(offerFor(changed,settings).priceCents,18000);
});
test('cannot publish paid orders with missing final costs, size, timing or verification',()=>{
  assert.throws(()=>offerFor(materials,{...settings,state:'open'}));
  assert.throws(()=>offerFor(confirmed,{...ready,state:'open'}));
  for(const editionLimit of [0,-1,1.5,51]) assert.throws(()=>offerFor(confirmed,{...ready,editionLimit}));
  const {link,items} = fixture();const v = verifyPaymentLink(link,items,offer);
  const open = {...ready,state:'open',paymentLinkId:link.id,paymentLinkUrl:link.url,stripeVerification:v};
  assert.equal(offerFor(confirmed,open).state,'open');
  assert.throws(()=>offerFor(confirmed,{...open,paymentLinkUrl:'https://buy.stripe.com/test_example'}));
  assert.throws(()=>offerFor(confirmed,{...open,paymentLinkUrl:'https://example.com/checkout'}));
  assert.throws(()=>offerFor(confirmed,{...open,editionLimit:13}));
  assert.throws(()=>offerFor(confirmed,{...open,dispatchEstimate:null}));
});
test('checkout parameters restrict quantity, edition size, shipping and payment methods',()=>{
  const params = paymentLinkParameters(offer,'price_example','shr_example');
  assert.equal(params['line_items[0][quantity]'],'1');
  assert.equal(params['line_items[0][adjustable_quantity][enabled]'],'false');
  assert.equal(params['shipping_address_collection[allowed_countries][0]'],'US');
  assert.equal(params['restrictions[completed_sessions][limit]'],'12');
  assert.equal(params['payment_method_types[1]'],'link');
  assert.throws(()=>paymentLinkParameters(offerFor(materials,settings),'p','s'));
});
test('checkout verification rejects unsafe or mismatched payment links',()=>{
  const {link,items} = fixture();assert.equal(verifyPaymentLink(link,items,offer).live,true);
  const mutations = [
    x=>x.link.livemode=false, x=>x.link.active=false,
    x=>x.link.shipping_address_collection.allowed_countries.push('CA'),
    x=>x.link.restrictions.completed_sessions.limit=50,
    x=>x.link.shipping_options[0].shipping_rate.fixed_amount.amount=0,
    x=>x.items.data[0].quantity=2,
    x=>x.items.data[0].adjustable_quantity.enabled=true,
    x=>x.items.data[0].price.unit_amount=100,
    x=>x.items.data.push(x.items.data[0]),
    x=>x.link.allow_promotion_codes=true,
    x=>x.link.automatic_tax.enabled=false,
    x=>x.link.payment_method_types=['card']
  ];
  for(const mutate of mutations){const data=fixture();mutate(data);assert.throws(()=>verifyPaymentLink(data.link,data.items,offer));}
});
test('published request page does not pretend to have accepted payment or reserved a unit',async()=>{
  const html=await readFile(new URL('dist/order/index.html',root),'utf8');
  assert(!html.includes('{{'));
  assert(html.includes('estimated price'));
  assert(html.includes('$190 before applicable tax'));
  assert(html.includes('Final edition size to be announced'));
  assert(html.includes('No payment or reservation yet'));
  assert(html.includes('mailto:jesse@enormousbrain.com?'));
  assert(!html.includes('href="https://buy.stripe.com/'));
  assert(!html.includes('sk_live_'));
});
