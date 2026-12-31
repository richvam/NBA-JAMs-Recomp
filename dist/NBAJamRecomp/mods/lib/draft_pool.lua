-- lib/draft_pool.lua - the players of T.E. 4.0 and SE 5.02 in the order of the game's name_sort
-- table (SELECT.ASM; 92 on each, not the same ones: SE has Jordan, Lewis, Laimbeer, Petrovic and
-- O'Neal in place of Gamble, Kukoc, Hunter, Benjamin and Nick Anderson). The place in this list is the place the game uses to find
-- a player's attribute table (ATL_t + place x 368 bits) and name calls (roadmap 6.F1). The game
-- itself has the names only as pictures; the labels are SELECT.ASM's.
local TE = {
  { place = 0, label = "MANNING", name = "Danny Manning" },
  { place = 1, label = "AUGMON", name = "Stacey Augmon" },
  { place = 2, label = "WILLIS", name = "Kevin Willis" },
  { place = 3, label = "BROWN", name = "Dee Brown" },
  { place = 4, label = "MCDAN", name = "Xavier McDaniel" },
  { place = 5, label = "GAMBLE", name = "Kevin Gamble" },
  { place = 6, label = "JOHNSN_L", name = "Larry Johnson" },
  { place = 7, label = "HAWKINS", name = "Hersey Hawkins" },
  { place = 8, label = "MOURN", name = "Alonzo Mourning" },
  { place = 9, label = "PIPPEN", name = "Scottie Pippen" },
  { place = 10, label = "ARMSTR", name = "B.J. Armstrong" },
  { place = 11, label = "KUKOC", name = "Toni Kukoc" },
  { place = 12, label = "GRANT_HC", name = "Horace Grant" },
  { place = 13, label = "PRICE", name = "Mark Price" },
  { place = 14, label = "DAUGHRTY", name = "Brad Daugherty" },
  { place = 15, label = "NANCE", name = "Larry Nance" },
  { place = 16, label = "JACK", name = "Jim Jackson" },
  { place = 17, label = "MASH", name = "Jamal Mashburn" },
  { place = 18, label = "MUTUMBO", name = "Dikembe Mutombo" },
  { place = 19, label = "LELLIS", name = "LaPhonso Ellis" },
  { place = 20, label = "ROGERS", name = "Rodney Rogers" },
  { place = 21, label = "THOMAS", name = "Isiah Thomas" },
  { place = 22, label = "DUMARS", name = "Joe Dumars" },
  { place = 23, label = "ELLIOT", name = "Sean Elliott" },
  { place = 24, label = "HUNTER", name = "Lindsey Hunter" },
  { place = 25, label = "THARDAWAY", name = "Tim Hardaway" },
  { place = 26, label = "MULLIN", name = "Chris Mullin" },
  { place = 27, label = "WEBBER", name = "Chris Webber" },
  { place = 28, label = "OLAJUWON", name = "Hakeem Olajuwon" },
  { place = 29, label = "MAXWELL", name = "Vernon Maxwell" },
  { place = 30, label = "HORRY", name = "Robert Horry" },
  { place = 31, label = "SMITH", name = "Kenny Smith" },
  { place = 32, label = "MILLER", name = "Reggie Miller" },
  { place = 33, label = "SEALY", name = "Malik Sealy" },
  { place = 34, label = "SMITS", name = "Rik Smits" },
  { place = 35, label = "WILKINS", name = "Dominique Wilkins" },
  { place = 36, label = "HARPER_R", name = "Ron Harper" },
  { place = 37, label = "ROBERTS", name = "Stanley Roberts" },
  { place = 38, label = "PEELER", name = "Anthony Peeler" },
  { place = 39, label = "DIVAC", name = "Vlade Divac" },
  { place = 40, label = "CAMPBELL", name = "Elden Campbell" },
  { place = 41, label = "WORTHY", name = "James Worthy" },
  { place = 42, label = "RICE", name = "Glen Rice" },
  { place = 43, label = "SEIKALY", name = "Rony Seikaly" },
  { place = 44, label = "MINER", name = "Harold Miner" },
  { place = 45, label = "BAKER", name = "Vin Baker" },
  { place = 46, label = "EDWARDS", name = "Blue Edwards" },
  { place = 47, label = "DAY", name = "Todd Day" },
  { place = 48, label = "LOHAUS", name = "Brad Lohaus" },
  { place = 49, label = "LAETNER", name = "Christian Laettner" },
  { place = 50, label = "PERSON", name = "Chuck Person" },
  { place = 51, label = "RIDER", name = "Isaiah Rider" },
  { place = 52, label = "COLEMAN", name = "Derrick Coleman" },
  { place = 53, label = "KANDERSON", name = "Kenny Anderson" },
  { place = 54, label = "CMORRIS", name = "Chris Morris" },
  { place = 55, label = "BENJAMIN", name = "Benoit Benjamin" },
  { place = 56, label = "EWING", name = "Patrick Ewing" },
  { place = 57, label = "MASON", name = "Anthony Mason" },
  { place = 58, label = "STARKS", name = "John Starks" },
  { place = 59, label = "OAKLEY", name = "Charles Oakley" },
  { place = 60, label = "HARPER_D", name = "Derek Harper" },
  { place = 61, label = "AHARDAWAY", name = "Anfernee Hardaway" },
  { place = 62, label = "NANDERSON", name = "Nick Anderson" },
  { place = 63, label = "SKILES", name = "Scott Skiles" },
  { place = 64, label = "WEATH", name = "Clarence Weatherspoon" },
  { place = 65, label = "BRAD", name = "Shawn Bradley" },
  { place = 66, label = "BARKLEY", name = "Charles Barkley" },
  { place = 67, label = "MAJERLE", name = "Dan Majerle" },
  { place = 68, label = "KJOHNSON", name = "Kevin Johnson" },
  { place = 69, label = "DREXLER", name = "Clyde Drexler" },
  { place = 70, label = "PORTER", name = "Terry Porter" },
  { place = 71, label = "CROBINSON", name = "Clifford Robinson" },
  { place = 72, label = "GRANT_HV", name = "Harvey Grant" },
  { place = 73, label = "SIMM", name = "Lionel Simmons" },
  { place = 74, label = "HURL", name = "Bobby Hurley" },
  { place = 75, label = "RICH", name = "Mitch Richmond" },
  { place = 76, label = "TISDALE", name = "Wayman Tisdale" },
  { place = 77, label = "WEBB", name = "Spud Webb" },
  { place = 78, label = "DROBINSON", name = "David Robinson" },
  { place = 79, label = "RODMAN", name = "Dennis Rodman" },
  { place = 80, label = "DELLIS", name = "Dale Ellis" },
  { place = 81, label = "KEMP", name = "Shawn Kemp" },
  { place = 82, label = "PAYTON", name = "Gary Payton" },
  { place = 83, label = "GILL", name = "Kendall Gill" },
  { place = 84, label = "SCHREMPF", name = "Detlef Schrempf" },
  { place = 85, label = "MALONE_K", name = "Karl Malone" },
  { place = 86, label = "STOCKTON", name = "John Stockton" },
  { place = 87, label = "BENOIT", name = "David Benoit" },
  { place = 88, label = "HORNACEK", name = "Jeff Hornacek" },
  { place = 89, label = "GUGLI", name = "Tom Gugliotta" },
  { place = 90, label = "ELLISON", name = "Pervis Ellison" },
  { place = 91, label = "CHEANEY", name = "Calbert Cheaney" },
}
if nba.game ~= "nbajamse" then return TE end

-- SE's own players and the order of its list
local name = { LEWIS = "Reggie Lewis", JORDAN = "Michael Jordan", LAIMBEER = "Bill Laimbeer",
  PETROVIC = "Drazen Petrovic", ONEAL = "Shaquille O'Neal" }
for _, p in ipairs(TE) do name[p.label] = p.name end
local SE = {}
for label in ([[
  MANNING AUGMON WILLIS LEWIS MCDAN BROWN JOHNSN_L HAWKINS MOURN JORDAN PIPPEN ARMSTR GRANT_HC
  PRICE DAUGHRTY NANCE JACK MASH HARPER_D MUTUMBO LELLIS ROGERS THOMAS LAIMBEER DUMARS ELLIOT
  THARDAWAY MULLIN WEBBER OLAJUWON MAXWELL HORRY SMITH MILLER SEALY SMITS WILKINS HARPER_R
  ROBERTS PEELER DIVAC CAMPBELL WORTHY RICE SEIKALY MINER BAKER EDWARDS DAY LOHAUS LAETNER PERSON
  RIDER COLEMAN PETROVIC KANDERSON CMORRIS EWING MASON STARKS OAKLEY ONEAL AHARDAWAY SKILES WEATH
  BRAD HORNACEK BARKLEY MAJERLE KJOHNSON DREXLER PORTER CROBINSON GRANT_HV SIMM HURL RICH TISDALE
  WEBB DROBINSON RODMAN DELLIS KEMP PAYTON GILL SCHREMPF MALONE_K STOCKTON BENOIT GUGLI ELLISON
  CHEANEY
]]):gmatch("%S+") do SE[#SE + 1] = { place = #SE, label = label, name = name[label] } end
return SE
