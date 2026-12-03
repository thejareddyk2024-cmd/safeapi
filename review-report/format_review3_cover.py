from docx import Document
from docx.shared import Pt,RGBColor, Inches
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
p='review-report/SafeAPI_Project_Review_3.docx'; d=Document(p)
# Refine existing cover title block
cover=d.paragraphs[:4]
cover[0].text='PROJECT REVIEW 3  |  COMPILER DESIGN'
cover[0].alignment=WD_ALIGN_PARAGRAPH.CENTER
for run in cover[0].runs: run.font.name='Calibri'; run.font.size=Pt(13); run.bold=True; run.font.color.rgb=RGBColor(30,91,75)
cover[1].text='SafeAPI'; cover[1].alignment=WD_ALIGN_PARAGRAPH.CENTER
for run in cover[1].runs: run.font.name='Cambria'; run.font.size=Pt(34); run.bold=True; run.font.color.rgb=RGBColor(20,48,39)
cover[2].text='A Domain-Specific Language and Compiler for Secure API Policy Enforcement'; cover[2].alignment=WD_ALIGN_PARAGRAPH.CENTER
for run in cover[2].runs: run.font.size=Pt(15); run.font.color.rgb=RGBColor(65,85,76)
cover[3].text='Compiler Design Course Project'; cover[3].alignment=WD_ALIGN_PARAGRAPH.CENTER
for run in cover[3].runs: run.font.size=Pt(12); run.italic=True
# Keep only supplied identity details; remove unspecified front page rows
T=d.tables[0]
while len(T.rows)>1: T._tbl.remove(T.rows[1]._tr)
T.rows[0].cells[0].text='STUDENT'; T.rows[0].cells[1].text='REGISTER NUMBER'
for name,reg in [('Kushal Bhogi','24BCE0909'),('K Theja Reddy','24BCE0952'),('PINJARI Ganesh','24BCE2570')]:
 cells=T.add_row().cells; cells[0].text=name; cells[1].text=reg
T.columns[0].width=Inches(3.7); T.columns[1].width=Inches(2.2)
for ri,row in enumerate(T.rows):
 for cell in row.cells:
  for para in cell.paragraphs:
   para.alignment=WD_ALIGN_PARAGRAPH.CENTER
   for run in para.runs:
    run.font.name='Calibri';run.font.size=Pt(11);run.bold=(ri==0)
  tcPr=cell._tc.get_or_add_tcPr(); shd=OxmlElement('w:shd'); shd.set(qn('w:fill'),'174F40' if ri==0 else ('EEF4F0' if ri%2 else 'FFFFFF')); tcPr.append(shd)
  if ri==0:
   for para in cell.paragraphs:
    for run in para.runs: run.font.color.rgb=RGBColor(255,255,255)
# Remove filler paragraph; replace with clean cover caption
cover[3].text='Project Review 3 Report'; cover[3].alignment=WD_ALIGN_PARAGRAPH.CENTER
# Save in place
d.save(p); print(p)
