import {get, put} from '@vercel/blob';
import {createInterestHandler} from '../server/quad-interest.mjs';

const handleInterest = createInterestHandler({put, get});

export const POST = handleInterest;
export const GET = handleInterest;
export const HEAD = handleInterest;
export const OPTIONS = handleInterest;
export const PUT = handleInterest;
export const PATCH = handleInterest;
export const DELETE = handleInterest;
