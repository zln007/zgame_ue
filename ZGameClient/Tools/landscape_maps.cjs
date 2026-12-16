// V2 odd-r maps. Coordinates are column then row. Keep independent from portrait MapInfo.
module.exports = [
  {id: 101, name:'裂谷要塞', cols:22,rows:14, playerCol:3, enemyCol:18, playerRow:6,enemyRow:6, cap:0,
   regions:[[104,1,9,11],[104,2,9,12],[104,3,10,11],[102,5,10,11],[102,6,9,11],[102,7,10,11],
            [103,10,9,10],[103,11,9,11],[101,10,12,13],[101,11,12,13],[101,12,10,12]]},
  {id: 102, name:'迷雾海峡', cols:16,rows:10, playerCol:2, enemyCol:13, playerRow:4,enemyRow:4, cap:0,
   regions:[[104,1,7,8],[104,2,7,8],[102,4,7,8],[102,5,7,8],[103,7,7,8],[103,8,7,8]]},
  // Keep saved indices stable. Both platforms use the full board for the pass.
  {id:103, name:'沉沙古关', cols:22,rows:14, playerCol:3, enemyCol:18, playerRow:6,enemyRow:6, cap:0,
   regions:[]}
].map(({regions,...m})=>{
  const cells=regions.flatMap(([terrainId,row,first,last])=>Array.from({length:last-first+1},(_,i)=>({
    terrainId,row,col:first+i,variant:(row+i)%2
  })));
  return {...m,cells,horizontal:true};
});
