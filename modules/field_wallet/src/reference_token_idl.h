#pragma once
// Canonical JSON from logos-blockchain/lez-programs 1a549ea9, artifacts/token-idl.json.
/*
MIT License

Copyright (c) 2026 Logos Blockchain

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
namespace field::token_review {
inline constexpr char kReferenceIdl[] = R"IDL({"events":[{"name":"NewDefinition","selector":"2799af9c1023acea","type":{"defined":"NewDefinition"}},{"name":"Transferred","selector":"dc1cd384aa229a4b","type":{"defined":"Transferred"}},{"name":"Minted","selector":"4e0b12efa56647fd","type":{"defined":"Minted"}},{"name":"Burned","selector":"64aadeae52914747","type":{"defined":"Burned"}},{"name":"AuthorityChanged","selector":"b34d3685a736db0e","type":{"defined":"AuthorityChanged"}}],"messages":[{"docs":"Create a fungible token.\n\nSent to the empty definition actor, which must be authorized. The initial supply\ngoes to `holding`, which must be empty and authorized too.","fields":[{"name":"name","type":"string"},{"name":"total_supply","type":"u128"},{"docs":"`Some(id)` makes the token mintable by `id`; `None` fixes the supply.","name":"mint_authority","type":{"option":"account_id"}},{"name":"holding","type":"account_id"}],"name":"NewDefinition","tag":0},{"docs":"Create a zero holding of `definition`.\n\nSent to the empty, authorized holding actor, which asks the definition to\ninitialize it. A holding of the same definition makes this a no-op.","fields":[{"name":"definition","type":"account_id"}],"name":"InitializeHolding","tag":1},{"docs":"Move `amount` from the receiving holding (authorized) to the holding at `to`,\nwhich must already hold the same token.","fields":[{"name":"to","type":"account_id"},{"name":"amount","type":"u128"}],"name":"Transfer","tag":2},{"docs":"Destroy `amount` from the receiving holding (authorized).","fields":[{"name":"amount","type":"u128"}],"name":"Burn","tag":3},{"docs":"Mint `amount` of `definition` into the holding at `to`.\n\nSent to the definition when it is its own authority (and authorized), otherwise to\nthe authority's actor (authorized), which forwards it.","fields":[{"name":"definition","type":"account_id"},{"name":"to","type":"account_id"},{"name":"amount","type":"u128"}],"name":"Mint","tag":4},{"docs":"Rotate (`Some`) or renounce (`None`) the mint authority. Routed like `Mint`.","fields":[{"name":"definition","type":"account_id"},{"name":"new_authority","type":{"option":"account_id"}}],"name":"SetAuthority","tag":5},{"docs":"Reply to the sender with this actor's state, as a `lee_core::program::StateReply`.","name":"ReadState","tag":6}],"name":"token","state_types":["TokenState"],"types":[{"fields":[{"name":"definition","type":"account_id"},{"name":"old","type":{"option":"account_id"}},{"name":"new","type":{"option":"account_id"}}],"kind":"struct","name":"AuthorityChanged"},{"fields":[{"name":"definition","type":"account_id"},{"name":"holding","type":"account_id"},{"name":"amount","type":"u128"}],"kind":"struct","name":"Burned"},{"fields":[{"name":"definition","type":"account_id"},{"name":"to","type":"account_id"},{"name":"amount","type":"u128"}],"kind":"struct","name":"Minted"},{"fields":[{"name":"definition","type":"account_id"},{"name":"holding","type":"account_id"},{"name":"name","type":"string"},{"name":"total_supply","type":"u128"},{"name":"authority","type":{"option":"account_id"}}],"kind":"struct","name":"NewDefinition"},{"fields":[{"name":"name","type":"string"},{"name":"total_supply","type":"u128"},{"docs":"`Some(id)` may mint and rotate or renounce the authority; `None` fixes the supply.","name":"authority","type":{"option":"account_id"}}],"kind":"struct","name":"TokenDefinition"},{"fields":[{"name":"definition_id","type":"account_id"},{"name":"balance","type":"u128"}],"kind":"struct","name":"TokenHolding"},{"kind":"enum","name":"TokenState","variants":[{"fields":[{"name":"0","type":{"defined":"TokenDefinition"}}],"name":"Definition"},{"fields":[{"name":"0","type":{"defined":"TokenHolding"}}],"name":"Holding"}]},{"fields":[{"name":"definition","type":"account_id"},{"name":"from","type":"account_id"},{"name":"to","type":"account_id"},{"name":"amount","type":"u128"}],"kind":"struct","name":"Transferred"}],"version":"2"})IDL";
}
