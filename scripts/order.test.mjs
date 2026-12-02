import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {offerFor,paymentLinkParameters,verifyPaymentLink} from '../commerce/offer.mjs';
import {stripeFromEnvironment,lockCheckoutQuantity,safeStripeError} from '../commerce/stripe.mjs';
const root = new URL('../',import.meta.url);
const read = async path => JSON.parse(await readFile(new URL(path,root),'utf8'));
const materials = await read('commerce/materials.json');
const settings = await read('commerce/settings.json');
const confirmed = {...materials,status:'confirmed'};
// This tax code is a test fixture, not a selection for the live Product.
const ready = {...settings,editionLimit:12,dispatchEstimate:'Ships within 4 weeks of payment.',productTaxCode:'txcd_34020027'};
const offer = offerFor(confirmed,ready);
const fixture = () => ({
  link:{id:'plink_example',url:'https://buy.stripe.com/example',livemode:true,active:true,metadata:{edition:'radio-01'},shipping_address_collection:{allowed_countries:['US']},restrictions:{completed_sessions:{limit:12}},shipping_options:[{shipping_rate:{type:'fixed_amount',fixed_amount:{amount:1500,currency:'usd'},tax_behavior:'exclusive'}}],automatic_tax:{enabled:true},allow_promotion_codes:false,payment_method_types:null},
  items:{has_more:false,data:[{id:'li_example',quantity:1,adjustable_quantity:{enabled:false},price:{unit_amount:17500,currency:'usd',type:'one_time',tax_behavior:'exclusive',custom_unit_amount:null,transform_quantity:null,product:{tax_code:ready.productTaxCode}}}]}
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
  assert.equal(params.line_items[0].quantity,1);
  assert.equal(params.line_items[0].adjustable_quantity.enabled,false);
  assert.deepEqual(params.shipping_address_collection.allowed_countries,['US']);
  assert.equal(params.restrictions.completed_sessions.limit,12);
  assert(!('payment_method_types' in params));
  assert.equal(params.invoice_creation.enabled,false);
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
    x=>x.items.data[0].price.tax_behavior='inclusive',
    x=>x.items.data[0].price.custom_unit_amount={enabled:true},
    x=>x.items.data[0].price.transform_quantity={divide_by:2,round:'up'},
    x=>x.items.data[0].price.product.tax_code='txcd_10000000',
    x=>delete x.items.data[0].adjustable_quantity,
    x=>x.items.data.push(x.items.data[0]),
    x=>x.link.allow_promotion_codes=true,
    x=>x.link.automatic_tax.enabled=false,
    x=>x.link.payment_method_types=['card']
  ];
  for(const mutate of mutations){const data=fixture();mutate(data);assert.throws(()=>verifyPaymentLink(data.link,data.items,offer));}
});
test('an omitted quantity setting requires a successful explicit lock of the same item',async()=>{
  const {link,items}=fixture();delete items.data[0].adjustable_quantity;
  assert.throws(()=>verifyPaymentLink(link,items,offer),/omitted quantity/);
  const calls=[];
  const stripe={paymentLinks:{update:async(id,params)=>{calls.push({id,params});return {id};}}};
  const proof=await lockCheckoutQuantity(stripe,link,items,offer.editionId);
  assert.equal(verifyPaymentLink(link,items,offer,{quantityLock:proof}).quantityLocked,true);
  assert.deepEqual(calls,[{id:link.id,params:{line_items:[{id:'li_example',quantity:1,adjustable_quantity:{enabled:false}}]}}]);
  assert.throws(()=>verifyPaymentLink(link,items,offer,{quantityLock:{...proof,lineItemId:'li_different'}}));
  await assert.rejects(()=>lockCheckoutQuantity(stripe,link,items,'another-edition'));
  const failed={paymentLinks:{update:async()=>{throw new Error('network failure');}}};
  await assert.rejects(()=>lockCheckoutQuantity(failed,link,items,offer.editionId));
});
test('keys must match the requested environment and errors never expose request context',()=>{
  const fakeTest=['rk','test','fixture'].join('_');
  const fakeLive=['rk','live','fixture'].join('_');
  assert(stripeFromEnvironment({env:{STRIPE_SECRET_KEY:fakeTest}}));
  assert.throws(()=>stripeFromEnvironment({live:true,env:{STRIPE_SECRET_KEY:fakeTest}}));
  assert.throws(()=>stripeFromEnvironment({env:{STRIPE_SECRET_KEY:fakeLive}}));
  assert.throws(()=>stripeFromEnvironment({env:{}}));
  const message=safeStripeError({type:'StripePermissionError',statusCode:403,message:fakeLive,request:{key:fakeLive}});
  assert(!message.includes(fakeLive));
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
